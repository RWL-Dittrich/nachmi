// Link and run test for aasdk on the unit (cross/README.md): libusb, OpenSSL (aasdk's TLS setup with its bundled
// certificate), protobuf (an Android Auto control message), Boost.Asio/Log, thread pool. Prints "linktest: OK".
#include <aasdk/Messenger/Cryptor.hpp>
#include <aasdk/Transport/SSLWrapper.hpp>
#include <aasdk/USB/USBWrapper.hpp>
#include <aap_protobuf/service/control/message/AudioFocusRequest.pb.h>
#include <aap_protobuf/service/control/message/AudioFocusRequestType.pb.h>
#include <boost/asio.hpp>
#include <boost/log/trivial.hpp>
#include <libusb.h>
#include <cstdio>
#include <thread>

int main()
{
    libusb_context *usb = nullptr;
    int r = libusb_init(&usb);
    std::printf("libusb_init: %d\n", r);
    if (r == 0) {
        aasdk::usb::USBWrapper wrapper(usb);
        libusb_device **list = nullptr;
        std::printf("usb devices: %zd\n", libusb_get_device_list(usb, &list));
        if (list) libusb_free_device_list(list, 1);
    }

    aasdk::messenger::Cryptor cryptor(std::make_shared<aasdk::transport::SSLWrapper>());
    cryptor.init();
    std::printf("cryptor init: ok\n");

    aap_protobuf::service::control::message::AudioFocusRequest req;
    req.set_audio_focus_type(aap_protobuf::service::control::message::AudioFocusRequestType::AUDIO_FOCUS_GAIN);
    std::string bytes = req.SerializeAsString();
    aap_protobuf::service::control::message::AudioFocusRequest back;
    std::printf("protobuf: %zu bytes, roundtrip %s\n", bytes.size(), back.ParseFromString(bytes) && back.audio_focus_type() == req.audio_focus_type() ? "ok" : "FAIL");

    boost::asio::io_service io;
    int ticks = 0;
    boost::asio::steady_timer t(io, std::chrono::milliseconds(50));
    t.async_wait([&](const boost::system::error_code &) { ticks++; });
    std::thread runner([&] { io.run(); });
    runner.join();
    BOOST_LOG_TRIVIAL(info) << "boost log works, timer ticks " << ticks;
    std::printf("linktest: %s\n", ticks == 1 ? "OK" : "FAIL");
    return ticks == 1 ? 0 : 1;
}
