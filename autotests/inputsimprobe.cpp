#include <QApplication>
#include <QFile>
#include <QMouseEvent>
#include <QPainter>
#include <QTextStream>
#include <QWidget>

class ProbeWindow : public QWidget
{
public:
    explicit ProbeWindow(const QString &logPath, QWidget *parent = nullptr)
        : QWidget(parent)
        , m_logPath(logPath)
    {
        setWindowTitle(QStringLiteral("LatteInputProbe"));
        setGeometry(100, 200, 900, 500);
        setMouseTracking(false);
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        writeLine(QStringLiteral("PRESS %1 %2 %3")
                      .arg(qRound(event->position().x()))
                      .arg(qRound(event->position().y()))
                      .arg(static_cast<int>(event->button())));
        event->accept();
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        writeLine(QStringLiteral("RELEASE %1 %2 %3")
                      .arg(qRound(event->position().x()))
                      .arg(qRound(event->position().y()))
                      .arg(static_cast<int>(event->button())));
        event->accept();
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), QColor(46, 72, 104));
        painter.setPen(Qt::white);
        painter.drawText(rect(), Qt::AlignCenter, QStringLiteral("Input Probe"));
    }

private:
    void writeLine(const QString &line) const
    {
        QFile file(m_logPath);
        if (file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
            QTextStream stream(&file);
            stream << line << Qt::endl;
            stream.flush();
        }
    }

    QString m_logPath;
};

int main(int argc, char **argv)
{
    QCoreApplication::setApplicationName(QStringLiteral("latteinputprobe"));
    QGuiApplication::setDesktopFileName(QStringLiteral("latteinputprobe"));
    QApplication app(argc, argv);
    const QString logPath = app.arguments().value(1, QStringLiteral("probe-clicks.log"));
    ProbeWindow window(logPath);
    window.show();
    return app.exec();
}
