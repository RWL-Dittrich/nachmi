/*
*  This file is part of openauto project.
*  Copyright (C) 2018 f1x.studio (Michal Szwaj)
*
*  openauto is free software: you can redistribute it and/or modify
*  it under the terms of the GNU General Public License as published by
*  the Free Software Foundation; either version 3 of the License, or
*  (at your option) any later version.

*  openauto is distributed in the hope that it will be useful,
*  but WITHOUT ANY WARRANTY; without even the implied warranty of
*  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
*  GNU General Public License for more details.
*
*  You should have received a copy of the GNU General Public License
*  along with openauto. If not, see <http://www.gnu.org/licenses/>.
*/


#include <f1x/openauto/Common/Log.hpp>
#include <f1x/openauto/autoapp/Service/Sensor/SensorService.hpp>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdlib>

namespace f1x::openauto::autoapp::service::sensor {
  SensorService::SensorService(boost::asio::io_service &ioService,
                               aasdk::messenger::IMessenger::Pointer messenger)
      : strand_(ioService),
        timer_(ioService),
        channel_(std::make_shared<aasdk::channel::sensorsource::SensorSourceService>(strand_, std::move(messenger))) {

  }

  void SensorService::start() {
    strand_.dispatch([this, self = this->shared_from_this()]() {
      if (is_file_exist("/tmp/night_mode_enabled")) {
        this->isNight = true;
      }
      this->sensorPolling();

      OPENAUTO_LOG(info) << "[SensorService] start()";
      channel_->receive(this->shared_from_this());
    });

  }

  void SensorService::stop() {
    // Set atomic flag first to prevent new timer callbacks from being scheduled
    this->stopPolling.store(true, std::memory_order_release);

    strand_.dispatch([this, self = this->shared_from_this()]() {
      // Cancel any pending timers to stop scheduling further polling callbacks immediately
      boost::system::error_code ec;
      this->timer_.cancel(ec);
      if (ec) {
        OPENAUTO_LOG(warning) << "[SensorService] timer cancel error: " << ec.message();
      }

      OPENAUTO_LOG(info) << "[SensorService] stop()";
    });
  }

  void SensorService::pause() {
    strand_.dispatch([this, self = this->shared_from_this()]() {
      OPENAUTO_LOG(info) << "[SensorService] pause()";
    });
  }

  void SensorService::resume() {
    strand_.dispatch([this, self = this->shared_from_this()]() {
      OPENAUTO_LOG(info) << "[SensorService] resume()";
    });
  }

  void SensorService::fillFeatures(
      aap_protobuf::service::control::message::ServiceDiscoveryResponse &response) {
    OPENAUTO_LOG(info) << "[SensorService] fillFeatures()";

    auto *service = response.add_channels();
    service->set_id(static_cast<uint32_t>(channel_->getId()));

    auto *sensorChannel = service->mutable_sensor_source_service();
    sensorChannel->add_sensors()->set_sensor_type(
        aap_protobuf::service::sensorsource::message::SensorType::SENSOR_DRIVING_STATUS_DATA);
    sensorChannel->add_sensors()->set_sensor_type(
        aap_protobuf::service::sensorsource::message::SensorType::SENSOR_NIGHT_MODE);
    // nachmi: the car's data (notes/projection-vehicle-data.md), as the vendor's app announced it, plus fuel and
    // environment; an electric car with CCS2 and Type 2 sockets.
    using namespace aap_protobuf::service::sensorsource::message;
    for (auto type : { SENSOR_LOCATION, SENSOR_SPEED, SENSOR_GPS_SATELLITE_DATA, SENSOR_FUEL, SENSOR_ENVIRONMENT_DATA,
                       SENSOR_ODOMETER, SENSOR_PARKING_BRAKE, SENSOR_GYROSCOPE_DATA })
      sensorChannel->add_sensors()->set_sensor_type(type);
    sensorChannel->add_supported_fuel_types(FUEL_TYPE_ELECTRIC);
    sensorChannel->add_supported_ev_connector_types(EV_CONNECTOR_TYPE_COMBO_2);
    sensorChannel->add_supported_ev_connector_types(EV_CONNECTOR_TYPE_MENNEKES);

    // nachmi: Google Maps EV routing. ev-model.bin is a SensorBatch holding one energy model (aa-proxy-rs's
    // ev_model.bin format, e.g. its Ford capture; scripts/fetch-ev-model.sh); its curves are sent as they are, the
    // battery part is replaced with the car's (sendCarData). No file: sensor 23 is not announced.
    const char *model = std::getenv("NACHMI_AA_EV_MODEL");
    const std::string modelPath = model ? model : "ev-model.bin";
    std::ifstream mf(modelPath, std::ios::binary);
    std::stringstream ms;
    ms << mf.rdbuf();
    evModel_.Clear();
    evPath_ = modelPath;
    evRaw_ = ms.str();
    if (mf && evModel_.ParseFromString(ms.str()) && evModel_.energy_model_data_size() > 0) {
      sensorChannel->add_sensors()->set_sensor_type(SENSOR_VEHICLE_ENERGY_MODEL_DATA);
      OPENAUTO_LOG(info) << "[SensorService] EV energy model loaded (" << modelPath << ", " << ms.str().size()
                         << " bytes): sensor 23 on";
    } else {
      evModel_.Clear();
      OPENAUTO_LOG(info) << "[SensorService] no EV energy model (ev-model.bin): sensor 23 off";
    }
  }

  void SensorService::onChannelOpenRequest(const aap_protobuf::service::control::message::ChannelOpenRequest &request) {
    OPENAUTO_LOG(info) << "[SensorService] onChannelOpenRequest()";
    OPENAUTO_LOG(debug) << "[SensorService] Channel Id: " << request.service_id() << ", Priority: "
                        << request.priority();

    aap_protobuf::service::control::message::ChannelOpenResponse response;
    const aap_protobuf::shared::MessageStatus status = aap_protobuf::shared::MessageStatus::STATUS_SUCCESS;
    response.set_status(status);

    auto promise = aasdk::channel::SendPromise::defer(strand_);
    promise->then([]() {},
                  std::bind(&SensorService::onChannelError, this->shared_from_this(), std::placeholders::_1));
    channel_->sendChannelOpenResponse(response, std::move(promise));

    channel_->receive(this->shared_from_this());
  }

  void SensorService::onSensorStartRequest(
      const aap_protobuf::service::sensorsource::message::SensorRequest &request) {
    OPENAUTO_LOG(info) << "[SensorService] onSensorStartRequest()";
    OPENAUTO_LOG(info) << "[SensorService] Request Type: " << request.type();

    aap_protobuf::service::sensorsource::message::SensorStartResponseMessage response;
    response.set_status(aap_protobuf::shared::MessageStatus::STATUS_SUCCESS);

    auto promise = aasdk::channel::SendPromise::defer(strand_);

    if (request.type() == aap_protobuf::service::sensorsource::message::SENSOR_DRIVING_STATUS_DATA) {
      promise->then(std::bind(&SensorService::sendDrivingStatusUnrestricted, this->shared_from_this()),
                    std::bind(&SensorService::onChannelError, this->shared_from_this(), std::placeholders::_1));
    } else if (request.type() == aap_protobuf::service::sensorsource::message::SensorType::SENSOR_NIGHT_MODE) {
      promise->then(std::bind(&SensorService::sendNightData, this->shared_from_this()),
                    std::bind(&SensorService::onChannelError, this->shared_from_this(), std::placeholders::_1));
    } else {
      // nachmi: car data; the first batch right after the answer, then on each change
      started_.insert(request.type());
      if (request.type() == aap_protobuf::service::sensorsource::message::SENSOR_VEHICLE_ENERGY_MODEL_DATA)
        evSent_.clear();  // a (re)start gets the model at once
      promise->then([this, self = this->shared_from_this()]() { this->sendCarData(); },
                    std::bind(&SensorService::onChannelError, this->shared_from_this(), std::placeholders::_1));
    }

    channel_->sendSensorStartResponse(response, std::move(promise));
    channel_->receive(this->shared_from_this());
  }

  void SensorService::sendDrivingStatusUnrestricted() {
    OPENAUTO_LOG(info) << "[SensorService] sendDrivingStatusUnrestricted()";
    aap_protobuf::service::sensorsource::message::SensorBatch indication;
    indication.add_driving_status_data()->set_status(
        aap_protobuf::service::sensorsource::message::DrivingStatus::DRIVE_STATUS_UNRESTRICTED);

    auto promise = aasdk::channel::SendPromise::defer(strand_);
    promise->then([]() {},
                  std::bind(&SensorService::onChannelError, this->shared_from_this(), std::placeholders::_1));
    channel_->sendSensorEventIndication(indication, std::move(promise));
  }

  void SensorService::sendNightData() {
    OPENAUTO_LOG(info) << "[SensorService] sendNightData()";
    aap_protobuf::service::sensorsource::message::SensorBatch indication;

    if (SensorService::isNight) {
      OPENAUTO_LOG(info) << "[SensorService] Night Mode Triggered";
      indication.add_night_mode_data()->set_night_mode(true);
    } else {
      OPENAUTO_LOG(info) << "[SensorService] Day Mode Triggered";
      indication.add_night_mode_data()->set_night_mode(false);
    }

    auto promise = aasdk::channel::SendPromise::defer(strand_);
    promise->then([]() {},
                  std::bind(&SensorService::onChannelError, this->shared_from_this(), std::placeholders::_1));
    channel_->sendSensorEventIndication(indication, std::move(promise));
    if (this->firstRun) {
      this->firstRun = false;
      this->previous = this->isNight;
    }
  }

  void SensorService::sensorPolling() {
    if (!this->stopPolling.load(std::memory_order_acquire)) {
      strand_.dispatch([this, self = this->shared_from_this()]() {
        // Check stopPolling again inside the dispatched handler to catch late stop() calls
        if (this->stopPolling.load(std::memory_order_acquire)) {
          OPENAUTO_LOG(info) << "[SensorService] sensorPolling() aborted due to stop.";
          return;
        }
        
        this->isNight = is_file_exist("/tmp/night_mode_enabled");
        if (this->previous != this->isNight && !this->firstRun) {
          this->previous = this->isNight;
          this->sendNightData();
        }
        if (++this->tick_ % 4 == 0)
          this->readCarData();
        // Final check before rescheduling to prevent race with stop()
        if (!this->stopPolling.load(std::memory_order_acquire)) {
          timer_.expires_from_now(boost::posix_time::milliseconds(250));
          timer_.async_wait(strand_.wrap(std::bind(&SensorService::sensorPolling, this->shared_from_this())));
        } else {
          OPENAUTO_LOG(info) << "[SensorService] sensorPolling() stopped, timer not rescheduled.";
        }
      });
    }
  }

  void SensorService::readCarData() {
    const char *path = std::getenv("NACHMI_AA_CAR_FILE");
    std::ifstream f(path ? path : "/tmp/nachmi-aa-car");
    std::stringstream ss;
    ss << f.rdbuf();
    if (ss.str() == carRaw_) {
      // nothing new, but the EV model is due again every 10 s (sendCarData)
      if (started_.count(aap_protobuf::service::sensorsource::message::SENSOR_VEHICLE_ENERGY_MODEL_DATA)
          && std::chrono::steady_clock::now() - evSentAt_ >= std::chrono::seconds(10))
        sendCarData();
      return;
    }
    carRaw_ = ss.str();
    car_.clear();
    std::string line;
    while (std::getline(ss, line)) {
      auto eq = line.find('=');
      if (eq != std::string::npos)
        car_[line.substr(0, eq)] = std::atof(line.c_str() + eq + 1);
    }
    sendCarData();
  }

  // Units as aasdk wants them: degrees e7, metres e2 / e3, m/s e3, bearing e6, temperature e3 (°C).
  void SensorService::sendCarData() {
    using namespace aap_protobuf::service::sensorsource::message;
    auto has = [this](const char *k) { return car_.count(k) > 0; };
    SensorBatch batch;
    if (started_.count(SENSOR_LOCATION) && car_["fix"] == 1 && has("lat") && has("lon")) {
      auto *l = batch.add_location_data();
      l->set_latitude_e7(std::lround(car_["lat"] * 1e7));
      l->set_longitude_e7(std::lround(car_["lon"] * 1e7));
      if (has("alt")) l->set_altitude_e2(std::lround(car_["alt"] * 100));
      if (has("accuracy")) l->set_accuracy_e3(std::lround(car_["accuracy"] * 1000));
      if (has("speed")) l->set_speed_e3(std::lround(car_["speed"] * 1000));
      if (has("heading")) l->set_bearing_e6(std::lround(car_["heading"] * 1e6));
    }
    if (started_.count(SENSOR_SPEED) && car_["fix"] == 1 && has("speed"))
      batch.add_speed_data()->set_speed_e3(std::lround(car_["speed"] * 1000));
    if (started_.count(SENSOR_GPS_SATELLITE_DATA) && has("satUsed")) {
      auto *g = batch.add_gps_satellite_data();
      g->set_number_in_use(int(car_["satUsed"]));
      g->set_number_in_view(int(has("satView") ? car_["satView"] : car_["satUsed"]));
    }
    if (started_.count(SENSOR_FUEL) && has("soc")) {
      auto *fu = batch.add_fuel_data();
      fu->set_fuel_level(int(car_["soc"]));
      if (has("range")) fu->set_range(int(car_["range"]));
      if (has("lowBattery")) fu->set_low_fuel_warning(car_["lowBattery"] == 1);
    }
    if (started_.count(SENSOR_ODOMETER) && has("odometer"))
      batch.add_odometer_data()->set_kms_e1(std::lround(car_["odometer"] * 10));
    if (started_.count(SENSOR_PARKING_BRAKE) && has("parkingBrake"))
      batch.add_parking_brake_data()->set_parking_brake(car_["parkingBrake"] == 1);
    // yaw only (the car's gyro gives the rate around the vertical axis): z, rad/s e3, + = turning left (assumed, as
    // Android's counter-clockwise-positive frame); only once a second, as the state file is written
    if (started_.count(SENSOR_GYROSCOPE_DATA) && has("yawRate"))
      batch.add_gyroscope_data()->set_rotation_speed_z_e3(std::lround(car_["yawRate"] * M_PI / 180 * 1000));
    if (started_.count(SENSOR_ENVIRONMENT_DATA) && has("outsideTemp"))
      batch.add_environment_data()->set_temperature_e3(std::lround(car_["outsideTemp"] * 1000));
    // The model is ~10 KB: send it when the phone starts sensor 23 and then only when SoC or outside temperature change.
    if (started_.count(SENSOR_VEHICLE_ENERGY_MODEL_DATA) && evModel_.energy_model_data_size() > 0 && has("soc")) {
      // usable capacity: our HMI's learned one (Energy, the last 1000 km), else the 2026-11-09 fit as make-ev-model.py
      const uint64_t capacityWh = has("capacityWh") && car_["capacityWh"] > 20000 ? uint64_t(car_["capacityWh"]) : 43700;
      const uint64_t energyWh = std::llround(std::min(std::max(car_["soc"], 0.0), 100.0) / 100 * capacityWh);
      const std::string key = std::to_string(energyWh) + "/" + (has("outsideTemp") ? std::to_string(car_["outsideTemp"]) : "");
      // and every 10 s regardless, as aa-proxy-rs does (its battery reader polls every 10 s)
      const auto now = std::chrono::steady_clock::now();
      if (key != evSent_ || now - evSentAt_ >= std::chrono::seconds(10)) {
        evSent_ = key;
        evSentAt_ = now;
        // our HMI writes the file again at its start with the consumption learned from the car (EvModel::update)
        std::ifstream mf(evPath_, std::ios::binary);
        std::stringstream ms;
        ms << mf.rdbuf();
        aap_protobuf::service::sensorsource::message::SensorBatch fresh;
        if (mf && ms.str() != evRaw_ && fresh.ParseFromString(ms.str()) && fresh.energy_model_data_size() > 0) {
          evRaw_ = ms.str();
          evModel_ = fresh;
          OPENAUTO_LOG(info) << "[SensorService] EV energy model read again (" << evRaw_.size() << " bytes)";
        }
        auto *m = batch.add_energy_model_data();
        *m = evModel_.energy_model_data(0);
        auto *b = m->mutable_battery();
        b->mutable_capacity()->set_wh(capacityWh);
        b->mutable_energy()->set_wh(energyWh);
        if (has("outsideTemp")) b->set_outside_temperature(float(car_["outsideTemp"]));
        OPENAUTO_LOG(info) << "[SensorService] EV energy model: " << energyWh << " of " << capacityWh << " Wh, "
                           << (has("outsideTemp") ? std::to_string(car_["outsideTemp"]) : std::string("?")) << " C";
      }
    }
    if (batch.ByteSizeLong() == 0)
      return;
    auto promise = aasdk::channel::SendPromise::defer(strand_);
    promise->then([]() {},
                  std::bind(&SensorService::onChannelError, this->shared_from_this(), std::placeholders::_1));
    channel_->sendSensorEventIndication(batch, std::move(promise));
  }

  bool SensorService::is_file_exist(const char *fileName) {
    std::ifstream ifile(fileName, std::ios::in);
    return ifile.good();
  }

  void SensorService::onChannelError(const aasdk::error::Error &e) {
    // OPERATION_ABORTED is expected during shutdown when messenger stops
    if (e.getCode() == aasdk::error::ErrorCode::OPERATION_ABORTED) {
      OPENAUTO_LOG(debug) << "[SensorService] onChannelError(): " << e.what() << " (expected during stop)";
    } else {
      OPENAUTO_LOG(error) << "[SensorService] onChannelError(): " << e.what();
    }
    
    // Stop polling on any channel error to prevent hanging on exit
    if (!this->stopPolling.load(std::memory_order_acquire)) {
      OPENAUTO_LOG(info) << "[SensorService] onChannelError(): stopping sensor polling due to channel error";
      this->stop();
    }
  }
}



