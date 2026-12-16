#include <QApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QSvgRenderer>
int main(int argc, char** argv)
{
    QApplication a(argc, argv);
    if (argc != 3 || !QDir().mkpath(QString::fromLocal8Bit(argv[2])))
    {
        return 1;
    }
    QString     root = argv[1];
    QString     out  = argv[2];
    QStringList files;
    for (auto dir : {root + "/components/lucide/icons",
                     root + "/src/Core/Res/Icons",
                     root + "/src/Res/Icon",
                     root + "/src/SerialTerminal/Resources",
                     root + "/src/App/Res/Status"})
    {
        const auto entries = QDir(dir).entryList({"*.svg"}, QDir::Files);
        if (entries.isEmpty())
        {
            return 5;
        }
        for (const auto& name : entries)
        {
            files << dir + "/" + name;
        }
    }
    for (double d : {1., 1.25, 1.5, 2.})
    {
        QImage im(QSize(900, ((files.size() + 5) / 6) * 88) * d, QImage::Format_ARGB32_Premultiplied);
        im.setDevicePixelRatio(d);
        im.fill(QColor("#f0f0f0"));
        QPainter p(&im);
        for (int i = 0; i < files.size(); ++i)
        {
            int   x = i % 6 * 150;
            int   y = i / 6 * 88;
            QFile f(files[i]);
            if (!f.open(QIODevice::ReadOnly))
            {
                return 2;
            }
            auto data = f.readAll();
            data.replace("currentColor", "#202020");
            QSvgRenderer r(data);
            if (!r.isValid())
            {
                return 3;
            }
            r.render(&p, QRectF(x + 12, y + 6, 16, 16));
            r.render(&p, QRectF(x + 42, y + 4, 24, 24));
            p.setOpacity(.15);
            r.render(&p, QRectF(x + 82, y + 4, 24, 24));
            p.setOpacity(1);
            p.setPen(Qt::black);
            p.drawText(QRect(x + 4, y + 33, 146, 52), Qt::TextWordWrap, QFileInfo(files[i]).baseName());
        }
        p.end();
        if (!im.save(out + QString("/Atlas%1.png").arg(qRound(d * 100))))
        {
            return 4;
        }
    }
    return 0;
}
