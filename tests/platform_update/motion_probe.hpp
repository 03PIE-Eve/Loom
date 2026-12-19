/** @file motion_probe.hpp
 * @brief 在独占测试工作台中读取窗口后备缓冲及其呈现时间，不采集桌面其他窗口。
 */
#pragma once
#include <QAbstractButton>
#include <QApplication>
#include <QPixmap>
#include <QBackingStore>
#include <QFile>
#include <QThread>
#include <array>
#include <algorithm>
#include <vector>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QOffscreenSurface>
#include <QImage>
#include <QToolButton>
#include <QWidget>
#include <QElapsedTimer>
#include <QTimer>
#include <QProgressBar>
#include <QPlainTextEdit>
#include <QDir>
#include <QEventLoop>
#include <iostream>
#include <stdexcept>

namespace {
/** @brief 只跟踪背景控件的重绘间隔，独立于窗口抓帧，排除视频写盘开销。 */
class PaintCadence final : public QObject {
public:
    /** @brief 在独立目录保存停止录制后的绘制事件时长。 */
    explicit PaintCadence(const QDir& folder) : times(folder.filePath("paint.csv"))
    {
        if (!times.open(QIODevice::WriteOnly)) throw std::runtime_error("cannot open paint log");
        times.write("state,us\n");
    }
    /** @brief 切换时先等过渡结束，记录稳定阶段的间隔分布。 */
    void measure(QWidget* surface, const char* state, int warmup)
    {
        auto serve = [](int ms) {
            QEventLoop loop;
            QTimer::singleShot(ms, Qt::PreciseTimer, &loop, &QEventLoop::quit);
            loop.exec();
        };
        serve(warmup);
        intervals.clear();
        intervals.reserve(2000);
        last = -1;
        clock.start();
        surface->installEventFilter(this);
        serve(4500);
        surface->removeEventFilter(this);
        if (intervals.empty()) throw std::runtime_error("no paint interval");
        for (const auto interval : intervals)
            times.write(QByteArray(state) + "," + QByteArray::number(interval) + "\n");
        if (!times.flush()) throw std::runtime_error("paint log failed");
        std::sort(intervals.begin(), intervals.end());
        const auto quantile = [&](size_t p) { return intervals[(intervals.size()*p+99)/100-1] / 1000.; };
        std::cout << "WINDOWS CADENCE state=" << state << " w=" << surface->window()->width()
                  << " h=" << surface->window()->height() << " samples=" << intervals.size()
                  << " fps=" << (intervals.size()*1000000./(last-first)) << " p50=" << quantile(50)
                  << " p95=" << quantile(95) << " max=" << quantile(100)
                  << " over50=" << (intervals.end()-std::upper_bound(intervals.begin(),intervals.end(),50000))
                  << std::endl;
    }
private:
    /** @brief 不读回帧，不改变窗口事件及绘制行为。 */
    bool eventFilter(QObject*, QEvent* event) override
    {
        if (event->type() == QEvent::Paint) {
            const auto now = clock.nsecsElapsed()/1000;
            if (last >= 0) intervals.push_back(now - last);
            else first = now;
            last = now;
        }
        return false;
    }
    QElapsedTimer clock;
    QFile times;
    qint64 last = -1, first = 0;
    std::vector<qint64> intervals;
};

/** @brief 一次绘制结束后保存已完成的窗口图像，写入离线编码所用的原始时间戳。 */
class WindowRecorder final : public QObject {
public:
    /** @brief 通过可见背景定位完整工作台顶层窗口。 */
    explicit WindowRecorder(QWidget* widget, const QDir& output)
        : banner(widget), window(widget->window()), raw(output.filePath("window.raw")), times(output.filePath("timing.csv"))
    {
        if (!times.open(QIODevice::WriteOnly) || !raw.open(QIODevice::WriteOnly))
            throw std::runtime_error("cannot open recording");
        times.write("us,state,width,height,source\n");
        watch.start();
        banner->installEventFilter(this);
        capture();
    }
    /** @brief 在同一时钟上按真实时间切换活动提示。 */
    void until(int ms, const QString& next)
    {
        const auto left = int(ms - watch.elapsed());
        if (left > 0) {
            QEventLoop loop;
            QTimer::singleShot(left, Qt::PreciseTimer, &loop, &QEventLoop::quit);
            loop.exec();
        }
        std::cout << "WINDOWS MOTION step=" << state.toStdString() << " time=" << watch.elapsed()
                  << " ms frames=" << frames << " paint=" << paints << std::endl;
        state = next;
    }
    /** @brief 停止监听并检查帧记录。 */
    void finish()
    {
        banner->removeEventFilter(this);
        const bool ok = raw.flush() && times.flush();
        raw.close();
        times.close();
        if (!ok || failed || frames < 60) throw std::runtime_error("insufficient frames");
    }
private:
    /** @brief 只观察背景重绘，事件循环返回后才访问合成结果。 */
    bool eventFilter(QObject* object, QEvent* event) override
    {
        if (object == banner && event->type() == QEvent::Paint && !inside) {
            ++paints;
            if (!queued) {
                queued = true;
                QTimer::singleShot(0, this, [this] { queued = false; capture(); });
            }
        }
        return false;
    }
    /** @brief 只记录本工作台，按时间戳回放，避免以帧数推算经过时间。 */
    void capture()
    {
        if (!raw.isOpen() || failed) return;
        const auto elapsed = watch.nsecsElapsed() / 1000;
        if (frames && elapsed - previous < 5000) return;
        previous = elapsed;
        inside = true;
        auto* backing = window->backingStore();
        auto* device = backing ? backing->paintDevice() : nullptr;
        const bool raster = device && device->devType() == QInternal::Image;
        const auto copy = raster ? QImage{} : window->grab().toImage();
        const auto& source = raster ? *static_cast<QImage*>(device) : copy;
        const auto frame = source.convertToFormat(QImage::Format_RGB32);
        const auto length = qint64(frame.sizeInBytes());
        failed = frame.isNull() || frame.bytesPerLine() != 4 * frame.width() || length > 16000000 ||
            frames > 2300 || raw.write(reinterpret_cast<const char*>(frame.constBits()),length) != length;
        times.write(QStringLiteral("%1,%2,%3,%4,%5\n").arg(elapsed).arg(state).arg(frame.width()).arg(frame.height())
                    .arg(raster ? "raster" : "widget").toUtf8());
        ++frames;
        inside = false;
    }
    QWidget* banner;
    QWidget* window;
    QFile raw, times;
    QElapsedTimer watch;
    qint64 previous = 0;
    int frames = 0, paints = 0;
    QString state = "start";
    bool queued = false, inside = false, failed = false;
};

/** @brief 固定当前已安装插件的活动提示，不提交、读取或发送任何会话内容。 */
void recordWindow(const QDir& output)
{
    QWidget* banner = nullptr;
    for (auto* w : QApplication::allWidgets())
        if (w->isVisible() && w->objectName() == "PluginRuntimeHomeBanner") banner = w;
    if (!banner) throw std::runtime_error("no visible Start surface");
    auto* window = banner->window();
    window->showNormal();
    window->setMaximumSize(1600,1000);
    window->resize(1192, 820);
    window->move(0, 0);
    window->raise();
    window->activateWindow();
    auto* drawer = window->findChild<QToolButton*>("PluginRuntimeStartPageDrawer");
    auto* view = window->findChild<QWidget*>("LoomAiStartConversation");
    if (!drawer || !drawer->isVisible() || !view) throw std::runtime_error("no AI start view");
    if (view->isVisible()) drawer->click();
    window->setProperty("PluginRuntimeReducedMotion",false);
    QEventLoop warmup;
    QTimer::singleShot(1400,&warmup,&QEventLoop::quit);
    warmup.exec();
    std::cout << "WINDOWS MOTION platform=" << QApplication::platformName().toStdString()
              << " dark=" << (banner->palette().color(QPalette::Window).lightness()<128)
              << " scale=" << window->devicePixelRatioF() << " width=" << window->width()
              << " height=" << window->height() << std::endl;
    auto* progress = window->findChild<QProgressBar*>("PluginRuntimePlatformUpdateProgress");
    if (!progress || progress->isVisible()) throw std::runtime_error("missing or stale update progress control");
    WindowRecorder recording(banner,output);
    recording.until(2600,"idle");
    QElapsedTimer latency;
    latency.start();
    drawer->click();
    std::cout << "WINDOWS MOTION click ms=" << latency.elapsed() << " view.dark=" << view->property("loomAiDark").toBool()
              << " parent=" << view->parentWidget()->palette().color(QPalette::Window).name().toStdString()
              << " view=" << view->palette().color(QPalette::Window).name().toStdString()
              << " clear=" << window->property("PluginRuntimeReducedTransparency").toBool() << std::endl;
    recording.until(7900,"work");
    if (!view->isVisible()) throw std::runtime_error("AI start page did not open");
    auto* editor = view->findChild<QPlainTextEdit*>("LoomAiComposer");
    if (!editor || !editor->isVisible() || !view->property("loomAiDark").toBool() ||
        editor->palette().color(QPalette::Text).lightness() <= 160 ||
        view->property("PluginRuntimeStartPageFooter").toInt() != 24)
        throw std::runtime_error("dark theme, composer or footer mismatch");
    std::cout << "WINDOWS MOTION text=" << editor->palette().color(QPalette::Text).name().toStdString()
              << " threads=" << QThread::idealThreadCount() << std::endl;
    view->setProperty("PluginRuntimeStartPageActivity",QStringLiteral("work"));
    recording.until(13200,"approval");
    view->setProperty("PluginRuntimeStartPageActivity",QStringLiteral("approval"));
    // 仅模拟原型进度回执，验证工作台的真实标题栏控件。绝不请求平台安装或下载。
    progress->setRange(0,0);
    progress->setValue(0);
    progress->show();
    for (const auto step : std::array<QPair<int,int>,9>{{{250,8},{1070,26},{1450,45},{2500,57},{3130,72},{3830,89},{4220,96},{4900,99},{5400,100}}}) {
        QTimer::singleShot(step.first, Qt::PreciseTimer, progress, [progress, step] {
            progress->setRange(0,100);
            progress->setValue(step.second);
        });
    }
    recording.until(17400,"resume");
    view->setProperty("PluginRuntimeStartPageActivity",QStringLiteral("work"));
    recording.until(20100,"return");
    if (!progress->isVisible() || progress->value()!=100) throw std::runtime_error("incomplete update indicator sequence");
    progress->hide();
    view->setProperty("PluginRuntimeStartPageActivity",QStringLiteral("idle"));
    recording.until(25000,"fold");
    drawer->click();
    recording.until(27000,"done");
    recording.finish();
    PaintCadence repaint(output);
    repaint.measure(banner, "overview", 1000);
    drawer->click();
    repaint.measure(banner, "idle", 1500);
    view->setProperty("PluginRuntimeStartPageActivity",QStringLiteral("work"));
    repaint.measure(banner, "work", 4800);
    view->setProperty("PluginRuntimeStartPageActivity",QStringLiteral("approval"));
    repaint.measure(banner, "approval", 2000);
    view->setProperty("PluginRuntimeStartPageActivity",QStringLiteral("idle"));
    drawer->click();
    std::cout << "WINDOWS MOTION threadedGL=" << QOpenGLContext::supportsThreadedOpenGL()
              << " live=" << view->property("PluginRuntimeStartPageActivity").toString().toStdString()
              << " actual=" << banner->property("PluginRuntimeStartRenderer").toString().toStdString() << std::endl;
    QOffscreenSurface surface;
    surface.create();
    QOpenGLContext probe;
    if (surface.isValid() && probe.create() && probe.makeCurrent(&surface)) {
        const auto* name = probe.functions()->glGetString(GL_RENDERER);
        if (name) std::cout << "WINDOWS MOTION driver=" << name << std::endl;
        probe.doneCurrent();
    }
}
} // namespace
