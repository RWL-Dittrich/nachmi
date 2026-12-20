// System bus helpers shared by the vendor-service adapters.
#pragma once
#include <QtCore/qstringlist.h>
#include <QtCore/qvariant.h>
#include <QtDBus/qdbusmessage.h>
#include <functional>

// A blocking call (timeout ms), logged as "<area>: method(args) -> <first reply value or error>". Only for quitting
// (destructors), where the answer must be in before we go; everything else uses callAsync.
QDBusMessage callLogged(const char *area, const QString &service, const QString &path, const QString &iface,
                        const char *method, const QVariantList &args, int timeout = 3000);

// The same without waiting: the UI thread goes on (a tap must never wait for a vendor service). Logged the same way
// when the reply comes; `done` (optional) then gets it.
void callAsync(const char *area, const QString &service, const QString &path, const QString &iface, const char *method,
               const QVariantList &args, QObject *context, std::function<void(const QDBusMessage &)> done = nullptr,
               int timeout = 3000);

// True when the service is on the bus now. Asking the bus daemon never starts (D-Bus-activates) the service,
// unlike calling it: the vendor Android Auto daemon is activatable.
bool onBus(const QString &service);

// Reading the USB service's properties: paths may come as 'o' or 's', arrays and maps inside a variant as
// QDBusArgument.
QString pathOf(const QVariant &v);
QStringList pathsOf(const QVariant &v);
QVariantMap mapOf(const QVariant &v);

// Any D-Bus value as plain Qt types: structures and arrays become QVariantList, dicts QVariantMap, variants unwrapped.
// For replies whose exact signature is not decoded yet (mms, AudioManager lists).
QVariant plainDBus(const QVariant &v);
