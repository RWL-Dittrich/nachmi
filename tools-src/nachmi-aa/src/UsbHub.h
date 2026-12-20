// UsbHub: aasdk's USBHub (../../openauto/aasdk/src/USB/USBHub.cpp, GPLv3) with what it did silently logged, and one retry.
// Why our own copy (car 2026-11-07 run-113, 2026-11-09 17:55): the wireless dongle (18d1:4ee1) came every ~10 s and
// was never switched to accessory mode, and aasdk's hub logs neither a failed open nor a failed switch.
// Also: aasdk's USBWrapper::hotplugRegisterCallback keeps the address of a local handle, so its cancel() deregistered a
// garbage id and every quit/resume could leave one more callback behind (two switches at once on one device). Here
// the callback is registered with libusb directly and its handle kept by value.
// Retry: a device still on the bus kRetrySeconds after it came, with no phone session started, is asked again, once.
// Stuck (NACHMI_AA_STUCK_EXIT=1, set by bootstart/run.sh, which then starts nachmi-aa again): one device that came
// kStuckArrivals times while we waited, with no phone session, ends nachmi-aa with exit code 3, so a fresh process
// (libusb, hub) gets the next visit. Off for the last restart and for stick runs (nachmi.cmd does not restart it).
// Deaf port (car 2026-11-25 16:46, run-1021): the adapter left for accessory mode, the kernel could not reset the port
// when it came back ("port 1 not reset yet"), suspended the root hub and then saw no plug at all until a restart of
// the unit. So: kDeafSeconds after an accessory-mode request, with the asked device gone and no device arrived since,
// the port's host driver is unbound and bound again (rebindPort), once per wait for a phone. Not tried on the car:
// whether that wakes the port.
// Quiet libusb (car 2026-12-20 17:09 and 17:40, runs 2367 and 2374): after its first devices libusb reported nothing
// more, not the dongle the kernel saw come three times, so no Android Auto that boot; the next boot was fine. Cause
// unknown. So while we wait for a phone, every kSysfsSeconds the kernel's devices (/sys/bus/usb/devices, NACHMI_AA_SYSFS)
// are compared with those libusb reported; one unreported in two checks in a row ends nachmi-aa with exit code 4 (with
// NACHMI_AA_STUCK_EXIT=1, as for exit 3), and the fresh process lists it at its start.
// aa.log lines: "USB <vid:pid> arrived|left|again: ...", and "USB hotplug: ..." for each step of libusb's hotplug
// (registering, registered, deregistering, deregistered, <vid:pid> in|out as libusb reports it).
#pragma once
#include <aasdk/USB/IAccessoryModeQueryChainFactory.hpp>
#include <aasdk/USB/IUSBHub.hpp>
#include <aasdk/USB/IUSBWrapper.hpp>
#include <boost/asio.hpp>
#include <libusb.h>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>

class UsbHub : public aasdk::usb::IUSBHub, public std::enable_shared_from_this<UsbHub> {
public:
    UsbHub(libusb_context *ctx, aasdk::usb::IUSBWrapper &usb, boost::asio::io_service &io,
           aasdk::usb::IAccessoryModeQueryChainFactory &chains);
    void start(Promise::Pointer promise) override;
    void cancel() override;

    static const int kRetrySeconds = 8;  // the dongle stays ~10 s before it drops off and comes again
    static const int kDeafSeconds = 10;  // a good switch is back in 0.5 s
    // Unbinds and binds `device` at the platform driver in `driverDir` (NACHMI_AA_USB_DRIVER, default the unit's
    // front port); logs each write. True when both writes worked.
    static bool rebindPort(const std::string &driverDir, const std::string &device = "ci_hdrc.0", int pauseMs = 500);
    static bool selfCheck();
    static const int kStuckArrivals = 4;  // a visit is ~10 s; the morning's session (2026-11-09) came 25 s after car on
    static const int kSysfsSeconds = 3;   // the dongle stays ~10 s: two checks and a restart fit in one visit
    // The USB devices (not root hubs, not interfaces) under a sysfs devices folder, by name ("1-1", "2-1.3").
    static std::set<std::string> kernelDevices(const std::string &dir);
    static bool sysfsSelfCheck();

private:
    static int onHotplug(libusb_context *, libusb_device *device, libusb_hotplug_event event, void *hub);
    void arrived(libusb_device *device, bool retry);
    void left(libusb_device *device);
    void retryLater(libusb_device *device, const std::string &name);
    void watchDeaf(libusb_device *device, const std::string &name);
    bool onBus(libusb_device *device);
    void stopRetries();
    void cameAgain(const std::string &id);
    std::string name(libusb_device *device);
    static std::string sysName(libusb_device *device);  // as sysfs names it; "" for a root hub
    void watchSysfs();

    struct Retry {
        libusb_device *device;
        std::shared_ptr<boost::asio::deadline_timer> timer;
    };

    libusb_context *ctx_;
    aasdk::usb::IUSBWrapper &usb_;
    boost::asio::io_service &io_;
    boost::asio::io_service::strand strand_;
    aasdk::usb::IAccessoryModeQueryChainFactory &chains_;
    Promise::Pointer promise_;
    bool registered_ = false;
    libusb_hotplug_callback_handle handle_ = 0;
    std::list<aasdk::usb::IAccessoryModeQueryChain::Pointer> running_;
    std::list<Retry> retries_;
    std::shared_ptr<boost::asio::deadline_timer> deaf_;  // runs from an accessory-mode request until any device arrives
    bool rebound_ = false;  // one rebind per wait for a phone
    std::map<std::string, int> came_;  // arrivals per vid:pid since the last session or quit
    const bool stuckExit_;
    std::mutex reportedMutex_;          // onHotplug runs on libusb's thread
    std::set<std::string> reported_;    // sysfs names libusb reported as in (and not out since)
    std::set<std::string> unreported_;  // in the kernel, not reported, at the last check
    std::shared_ptr<boost::asio::deadline_timer> sysfsTimer_;
};
