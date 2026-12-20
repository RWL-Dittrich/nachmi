#include "UsbHub.h"
#include <aasdk/Error/Error.hpp>
#include <f1x/openauto/Common/Log.hpp>
#include <boost/log/core.hpp>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <dirent.h>
#include <iterator>
#include <sys/stat.h>
#include <fstream>
#include <unistd.h>
#include <thread>

using aasdk::error::Error;
using aasdk::error::ErrorCode;
using aasdk::usb::DeviceHandle;
using aasdk::usb::IAccessoryModeQueryChain;

static const uint16_t kGoogle = 0x18D1, kAoap = 0x2D00, kAoapAdb = 0x2D01;

UsbHub::UsbHub(libusb_context *ctx, aasdk::usb::IUSBWrapper &usb, boost::asio::io_service &io,
               aasdk::usb::IAccessoryModeQueryChainFactory &chains)
    : ctx_(ctx), usb_(usb), io_(io), strand_(io), chains_(chains),
      stuckExit_(std::getenv("NACHMI_AA_STUCK_EXIT") && std::strcmp(std::getenv("NACHMI_AA_STUCK_EXIT"), "1") == 0) {}

void UsbHub::start(Promise::Pointer promise)
{
    strand_.dispatch([this, self = shared_from_this(), promise = std::move(promise)]() mutable {
        if (promise_)
            promise_->reject(Error(ErrorCode::OPERATION_ABORTED));
        promise_ = std::move(promise);
        if (registered_)
            return;
        // the "hotplug:" and "opening" lines: which step a deaf hub stopped at (car 2026-11-17 14:53, nothing after resume)
        OPENAUTO_LOG(info) << "[nachmi-aa] USB hotplug: registering";
        // ENUMERATE: devices already on the bus come as arrivals too
        int r = libusb_hotplug_register_callback(
            ctx_, libusb_hotplug_event(LIBUSB_HOTPLUG_EVENT_DEVICE_ARRIVED | LIBUSB_HOTPLUG_EVENT_DEVICE_LEFT),
            LIBUSB_HOTPLUG_ENUMERATE, LIBUSB_HOTPLUG_MATCH_ANY, LIBUSB_HOTPLUG_MATCH_ANY, LIBUSB_HOTPLUG_MATCH_ANY,
            &UsbHub::onHotplug, this, &handle_);
        registered_ = r == 0;
        OPENAUTO_LOG(info) << "[nachmi-aa] USB hotplug: registered";
        if (!sysfsTimer_)
            watchSysfs();
        if (!registered_)
            OPENAUTO_LOG(error) << "[nachmi-aa] USB: hotplug not registered: " << libusb_error_name(r);
    });
}

void UsbHub::cancel()
{
    strand_.dispatch([this, self = shared_from_this()]() {
        if (promise_) {
            promise_->reject(Error(ErrorCode::OPERATION_ABORTED));
            promise_.reset();
        }
        for (auto &c : running_)
            c->cancel();
        stopRetries();
        came_.clear();
        rebound_ = false;
        if (deaf_)
            deaf_->cancel();
        if (registered_) {
            OPENAUTO_LOG(info) << "[nachmi-aa] USB hotplug: deregistering";
            libusb_hotplug_deregister_callback(ctx_, handle_);
            registered_ = false;
            OPENAUTO_LOG(info) << "[nachmi-aa] USB hotplug: deregistered";
        }
    });
}

// libusb's event thread (or inside register, for ENUMERATE): only hand over, the work runs on the strand
int UsbHub::onHotplug(libusb_context *, libusb_device *device, libusb_hotplug_event event, void *hub_)
{
    auto self = static_cast<UsbHub *>(hub_)->shared_from_this();
    libusb_ref_device(device);
    const bool in = event == LIBUSB_HOTPLUG_EVENT_DEVICE_ARRIVED;
    libusb_device_descriptor d{};
    libusb_get_device_descriptor(device, &d);
    char id[10];
    std::snprintf(id, sizeof id, "%04x:%04x", d.idVendor, d.idProduct);
    OPENAUTO_LOG(info) << "[nachmi-aa] USB hotplug: " << id << (in ? " in" : " out") << " (from libusb, before the strand)";
    const std::string sys = sysName(device);
    if (!sys.empty()) {
        auto hub = static_cast<UsbHub *>(hub_);
        std::lock_guard<std::mutex> lock(hub->reportedMutex_);
        if (in)
            hub->reported_.insert(sys);
        else
            hub->reported_.erase(sys);
    }
    self->strand_.post([self, device, in]() {
        if (in)
            self->arrived(device, false);
        else
            self->left(device);
        libusb_unref_device(device);
    });
    return 0;
}

std::string UsbHub::sysName(libusb_device *device)
{
    uint8_t ports[8];
    const int n = libusb_get_port_numbers(device, ports, sizeof ports);
    if (n <= 0)
        return "";
    std::string s = std::to_string(libusb_get_bus_number(device)) + "-";
    for (int i = 0; i < n; i++)
        s += (i ? "." : "") + std::to_string(ports[i]);
    return s;
}

std::set<std::string> UsbHub::kernelDevices(const std::string &dir)
{
    std::set<std::string> l;
    if (DIR *d = opendir(dir.c_str())) {
        while (dirent *e = readdir(d)) {
            const std::string s = e->d_name;  // devices: <bus>-<port>[.<port>...]; root hubs usbN, interfaces have ':'
            const size_t dash = s.find('-');
            if (dash != std::string::npos && dash > 0 && dash + 1 < s.size()
                && s.find_first_not_of("0123456789.-") == std::string::npos)
                l.insert(s);
        }
        closedir(d);
    }
    return l;
}

bool UsbHub::sysfsSelfCheck()
{
    char dir[] = "/tmp/nachmi-aa-sysfs-XXXXXX";
    if (!mkdtemp(dir))
        return false;
    const std::string d = dir;
    for (const char *n : { "1-1", "usb1", "1-1:1.0", "2-1.3", "2-1.3:1.2" })
        mkdir((d + "/" + n).c_str(), 0700);
    const bool ok = kernelDevices(d) == std::set<std::string>{ "1-1", "2-1.3" };
    for (const char *n : { "1-1", "usb1", "1-1:1.0", "2-1.3", "2-1.3:1.2" })
        rmdir((d + "/" + n).c_str());
    rmdir(dir);
    return ok;
}

// On the strand, every kSysfsSeconds for the life of the process; does something only while we wait for a phone.
void UsbHub::watchSysfs()
{
    sysfsTimer_ = std::make_shared<boost::asio::deadline_timer>(io_, boost::posix_time::seconds(kSysfsSeconds));
    sysfsTimer_->async_wait(strand_.wrap([this, self = shared_from_this()](const boost::system::error_code &ec) {
        if (ec)
            return;
        std::set<std::string> missing;
        if (promise_) {
            const char *dir = std::getenv("NACHMI_AA_SYSFS");
            const std::set<std::string> kernel = kernelDevices(dir ? dir : "/sys/bus/usb/devices");
            std::lock_guard<std::mutex> lock(reportedMutex_);
            std::set_difference(kernel.begin(), kernel.end(), reported_.begin(), reported_.end(),
                                std::inserter(missing, missing.end()));
        }
        for (const std::string &s : missing) {
            if (!unreported_.count(s))
                continue;
            if (!stuckExit_) {
                OPENAUTO_LOG(info) << "[nachmi-aa] USB " << s << ": in the kernel, not reported by libusb (no exit: "
                                   << "NACHMI_AA_STUCK_EXIT not 1)";
                break;
            }
            OPENAUTO_LOG(info) << "[nachmi-aa] USB " << s << ": in the kernel for " << kSysfsSeconds
                               << " s, not reported by libusb: exiting (4), run.sh starts nachmi-aa again";
            boost::log::core::get()->flush();
            std::fflush(nullptr);
            std::_Exit(4);  // no session runs (we were waiting): nothing to close but what the kernel closes
        }
        unreported_ = missing;
        watchSysfs();
    }));
}

std::string UsbHub::name(libusb_device *device)
{
    libusb_device_descriptor d;
    if (usb_.getDeviceDescriptor(device, d) != 0)
        return "?";
    char s[10];
    std::snprintf(s, sizeof s, "%04x:%04x", d.idVendor, d.idProduct);
    return s;
}

void UsbHub::arrived(libusb_device *device, bool retry)
{
    libusb_device_descriptor d;
    if (usb_.getDeviceDescriptor(device, d) != 0) {
        OPENAUTO_LOG(info) << "[nachmi-aa] USB device arrived: no descriptor";
        return;
    }
    if (d.bDeviceClass == LIBUSB_CLASS_HUB)  // the root hub (ENUMERATE), never a phone
        return;
    if (deaf_ && !retry)
        deaf_->cancel();  // the port hears: no rebind
    const std::string id = name(device), what = retry ? " again" : " arrived";
    if (!promise_) {
        OPENAUTO_LOG(info) << "[nachmi-aa] USB " << id << what << ": not waiting for a phone (idle, or a session runs)";
        return;
    }
    const bool aoap = d.idVendor == kGoogle && (d.idProduct == kAoap || d.idProduct == kAoapAdb);
    if (!retry && !aoap)
        cameAgain(id);
    OPENAUTO_LOG(info) << "[nachmi-aa] USB " << id << what << ": opening";
    DeviceHandle handle;
    int r = usb_.open(device, handle);
    if (r != 0) {
        OPENAUTO_LOG(info) << "[nachmi-aa] USB " << id << what << ": open failed: " << libusb_error_name(r);
        if (!retry)
            retryLater(device, id);
        return;
    }
    if (aoap) {
        OPENAUTO_LOG(info) << "[nachmi-aa] USB " << id << what << ": in accessory mode";
        stopRetries();
        came_.clear();
        rebound_ = false;
        promise_->resolve(std::move(handle));
        promise_.reset();
        return;
    }
    OPENAUTO_LOG(info) << "[nachmi-aa] USB " << id << what << ": asking for accessory mode";
    std::this_thread::sleep_for(std::chrono::milliseconds(1000));  // as aasdk's hub ("Workaround for VMware")
    running_.push_back(chains_.create());
    auto it = std::prev(running_.end());
    auto chain = IAccessoryModeQueryChain::Promise::defer(strand_);
    chain->then(
        [this, self = shared_from_this(), it, id, device](DeviceHandle) {
            running_.erase(it);
            OPENAUTO_LOG(info) << "[nachmi-aa] USB " << id << ": accessory mode asked for, waiting for it to come back";
            watchDeaf(device, id);
            libusb_unref_device(device);
        },
        [this, self = shared_from_this(), it, id, device](const Error &e) {
            running_.erase(it);
            OPENAUTO_LOG(info) << "[nachmi-aa] USB " << id << ": accessory mode switch failed: " << e.what();
            libusb_unref_device(device);
        });
    libusb_ref_device(device);  // for the two handlers above: exactly one of them runs
    (*it)->start(std::move(handle), std::move(chain));
    if (!retry)
        retryLater(device, id);
}

void UsbHub::watchDeaf(libusb_device *device, const std::string &id)
{
    if (rebound_ || !promise_)
        return;
    if (deaf_)
        deaf_->cancel();
    libusb_ref_device(device);
    auto t = deaf_ = std::make_shared<boost::asio::deadline_timer>(io_, boost::posix_time::seconds(kDeafSeconds));
    t->async_wait(strand_.wrap([this, self = shared_from_this(), device, t, id](const boost::system::error_code &ec) {
        if (deaf_ == t)
            deaf_.reset();
        // still on the bus: it did not switch, the retry and the stuck count deal with that
        if (!ec && promise_ && !rebound_ && !onBus(device)) {
            rebound_ = true;
            OPENAUTO_LOG(info) << "[nachmi-aa] USB " << id << ": gone for accessory mode and no device for " << kDeafSeconds
                               << " s: the port looks deaf, binding its driver again";
            const char *dir = std::getenv("NACHMI_AA_USB_DRIVER");
            rebindPort(dir ? dir : "/sys/bus/platform/drivers/ci_hdrc");
        }
        libusb_unref_device(device);
    }));
}

bool UsbHub::rebindPort(const std::string &driverDir, const std::string &device, int pauseMs)
{
    bool ok = true;
    for (const char *step : {"unbind", "bind"}) {
        std::ofstream f(driverDir + "/" + step);
        f << device << std::flush;
        const int e = errno;
        OPENAUTO_LOG(info) << "[nachmi-aa] USB port: " << step << " " << device << ": " << (f ? "ok" : std::strerror(e));
        ok = ok && f;
        if (!std::strcmp(step, "unbind"))
            std::this_thread::sleep_for(std::chrono::milliseconds(pauseMs));
    }
    return ok;
}

bool UsbHub::selfCheck()
{
    char dir[] = "/tmp/nachmi-aa-rebind-XXXXXX";
    if (!mkdtemp(dir))
        return false;
    const std::string d = dir;
    std::string a, b;
    std::ifstream u, v;
    const bool ok = rebindPort(d, "self-check", 0) && (u.open(d + "/unbind"), std::getline(u, a)) && (v.open(d + "/bind"), std::getline(v, b))
                    && a == "self-check" && b == "self-check";
    std::remove((d + "/unbind").c_str());
    std::remove((d + "/bind").c_str());
    rmdir(dir);
    return ok;
}


void UsbHub::left(libusb_device *device)
{
    OPENAUTO_LOG(info) << "[nachmi-aa] USB " << name(device) << " left";
    for (auto &r : retries_)
        if (r.device == device)
            r.timer->cancel();
}

void UsbHub::retryLater(libusb_device *device, const std::string &id)
{
    libusb_ref_device(device);
    auto t = std::make_shared<boost::asio::deadline_timer>(io_, boost::posix_time::seconds(kRetrySeconds));
    retries_.push_back({device, t});
    t->async_wait(strand_.wrap([this, self = shared_from_this(), device, t, id](const boost::system::error_code &ec) {
        retries_.remove_if([&t](const Retry &r) { return r.timer == t; });
        if (!ec && promise_ && onBus(device)) {
            OPENAUTO_LOG(info) << "[nachmi-aa] USB " << id << ": no phone after " << kRetrySeconds << " s, asking again";
            arrived(device, true);
        }
        libusb_unref_device(device);
    }));
}

bool UsbHub::onBus(libusb_device *device)
{
    aasdk::usb::DeviceListHandle list;
    if (usb_.getDeviceList(list) < 0)
        return false;
    return std::find(list->begin(), list->end(), device) != list->end();
}

void UsbHub::cameAgain(const std::string &id)
{
    if (++came_[id] != kStuckArrivals)
        return;
    if (!stuckExit_) {
        OPENAUTO_LOG(info) << "[nachmi-aa] USB " << id << " came " << kStuckArrivals
                           << " times without a phone session (no exit: NACHMI_AA_STUCK_EXIT not 1)";
        return;
    }
    OPENAUTO_LOG(info) << "[nachmi-aa] USB " << id << " came " << kStuckArrivals
                       << " times without a phone session: exiting (3), run.sh starts nachmi-aa again";
    boost::log::core::get()->flush();
    std::fflush(nullptr);
    std::_Exit(3);  // no session runs (we were waiting): nothing to close but what the kernel closes
}

// each timer's handler still runs (operation_aborted) and drops its device reference
void UsbHub::stopRetries()
{
    for (auto &r : retries_)
        r.timer->cancel();
}
