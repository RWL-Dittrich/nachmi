// QML `image://icon/<name>/<colour>`: a line icon from qml/icons/ (white SVG strokes) tinted to the colour (hex
// without '#', rrggbb or aarrggbb). Replaces Image + ColorOverlay in Icon.qml: one plain Image instead of an offscreen
// layer and a shader per icon, and Qt's pixmap cache shares one texture between icons of the same name, colour and size.
#pragma once
#include <QtCore/qdir.h>
#include <QtGui/qcolor.h>
#include <QtGui/qimagereader.h>
#include <QtGui/qpainter.h>
#include <QtQuick/qquickimageprovider.h>

class IconProvider : public QQuickImageProvider {
public:
    explicit IconProvider(const QString &iconDir) : QQuickImageProvider(Image), dir(iconDir) {}

    QImage requestImage(const QString &id, QSize *size, const QSize &requested) override
    {
        const QString name = id.section('/', 0, 0), colour = id.section('/', 1, 1);
        QImageReader r(QDir(dir).filePath(name + ".svg"));
        if (requested.isValid())
            r.setScaledSize(requested);
        QImage img = r.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        if (!img.isNull()) {
            QPainter p(&img);
            p.setCompositionMode(QPainter::CompositionMode_SourceIn);  // keep the strokes' alpha, take the colour
            p.fillRect(img.rect(), QColor("#" + colour));
        }
        if (size)
            *size = img.size();
        return img;
    }

private:
    QString dir;
};
