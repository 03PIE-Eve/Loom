/** @file first_open_probe.hpp
 * @brief 只测隔离桌面首次进入对话的重绘与 Qt 事件。禁止在用户进程中启用。
 */
#pragma once
#include <QApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFontMetrics>
#include <QImage>
#include <QPainter>
#include <QLayout>
#include <QFrame>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QTimer>
#include <QThread>
#include <QToolButton>
#include <QWidget>
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
/** @brief 只记类名、Qt 测试控件名和事件耗时，不抓取窗口内容。 */
class TraceApplication final : public QApplication {
    struct Span {
        qint64 start;
        qint64 elapsed;
        QString name;
        const char* type;
        int kind;
        int level;
    };
    std::vector<Span> events_;
    std::vector<qint64> paints_;
    QElapsedTimer clock_;
    QWidget* canvas_ = nullptr;
    int depth_ = 0;
    int batches_ = 0;
    qint64 batchMax_ = 0;
    qint64 batchTotal_ = 0;
public:
    using QApplication::QApplication;
    /** @brief 在点击前约半秒开始，接收控件的实际绘制通知。 */
    void begin(QWidget* canvas)
    {
        events_.clear();
        events_.reserve(8000);
        paints_.clear();
        paints_.reserve(1000);
        clock_.start();
        canvas_ = canvas;
    }
    /** @brief 输出最慢的几个事件与跨越点击时刻的重绘时长。 */
    void summarize(qint64 click, qint64 clicked, const QString& condition, int trial)
    {
        canvas_ = nullptr;
        const auto it = std::upper_bound(paints_.begin(), paints_.end(), click);
        if (it == paints_.begin() || it == paints_.end()) throw std::runtime_error("missing background paints");
        const auto prefix = (condition.endsWith("-resize") ? "RESIZE " : "FIRST ") + condition.toStdString() + " pass=" + std::to_string(trial);
        if (trial==1) {
            qint64 prePeak=0, time=0;
            int slow=0;
            for (auto f=paints_.begin()+1; f!=it; ++f) {
                const auto gap=*f-*(f-1);
                if (gap>prePeak) { prePeak=gap; time=*(f-1); }
                if (gap>50000) ++slow;
            }
            std::cout<<"PRECHECK stage="<<condition.toStdString()<<" preRollMaxUs="<<prePeak
                     <<" startUs="<<time<<" over50="<<slow
                     <<" timerCount="<<batches_<<" timerMaxUs="<<batchMax_<<" timerSumUs="<<batchTotal_<<std::endl;
        }
        qint64 worst = 0;
        qint64 when = 0;
        int slow = 0;
        for (auto f=it; f != paints_.end(); ++f) {
            const auto gap = *f - *(f-1);
            if (gap > worst) { worst = gap; when = *(f-1) - click; }
            if (gap > 50000) ++slow;
        }
        std::cout << prefix << " clickUs=" << clicked-click << " nextUs=" << *it-click
                  << " gapUs=" << *it-*(it-1) << " worstUs=" << worst << " at=" << when
                  << " over50=" << slow << " count=" << paints_.size() << std::endl;
        std::sort(events_.begin(), events_.end(), [](const auto& a,const auto& b){ return a.elapsed > b.elapsed; });
        int seen = 0;
        for (const auto& e : events_) {
            if (e.start + e.elapsed < click || e.start > click + 500000 || e.elapsed < 1800) continue;
            if (++seen>18) break;
            std::cout << prefix << " eventUs=" << e.elapsed << " at=" << e.start-click
                      << " level=" << e.level << " event=" << e.kind << " class=" << e.type << " name="
                      << e.name.left(48).toStdString() << std::endl;
        }
    }
    qint64 now() const { return clock_.nsecsElapsed()/1000; }
    bool notify(QObject* target, QEvent* event) override
    {
        if (QThread::currentThread()!=thread()) return QApplication::notify(target,event);
        if (event->type()==QEvent::Timer && target->objectName()=="LoomAiMeasureLabels") {
            QElapsedTimer watch;
            watch.start();
            const bool result=QApplication::notify(target,event);
            const qint64 us=watch.nsecsElapsed()/1000;
            ++batches_;
            batchMax_=std::max(batchMax_,us);
            batchTotal_+=us;
            return result;
        }
        if (!canvas_) return QApplication::notify(target,event);
        const auto t=now();
        const auto type=target->metaObject()->className();
        const auto name=target->objectName();
        const int kind=event->type();
        const int level=depth_++;
        if (target==canvas_ && kind==QEvent::Paint) paints_.push_back(t);
        bool result=QApplication::notify(target,event);
        --depth_;
        const auto dt=now()-t;
        if (dt>=800) events_.push_back({t,dt,name,type,kind,level});
        return result;
    }
};

/** @brief 预热只使用像素缓冲，既不显示视图也不更改其布局。 */
void examineFirstOpen(const QString& condition)
{
    auto* app=static_cast<TraceApplication*>(qApp);
    auto wait=[](int ms){
        QEventLoop loop;
        QTimer::singleShot(ms,Qt::PreciseTimer,&loop,&QEventLoop::quit);
        loop.exec();
    };
    QWidget* banner=nullptr;
    for (auto* w : QApplication::allWidgets())
        if (w->isVisible() && w->objectName()=="PluginRuntimeHomeBanner") banner=w;
    if (!banner) throw std::runtime_error("missing backdrop");
    auto* window=banner->window();
    window->showNormal();
    window->resize(1192,820);
    window->move(0,0);
    window->raise();
    window->activateWindow();
    auto* drawer=window->findChild<QToolButton*>("PluginRuntimeStartPageDrawer");
    auto* view=window->findChild<QWidget*>("LoomAiStartConversation");
    if (!drawer || !view) throw std::runtime_error("missing initial view");
    if (view->isVisible()) drawer->click();
    auto* editor=view->findChild<QPlainTextEdit*>("LoomAiComposer");
    if (!editor) throw std::runtime_error("missing composer");
    window->setProperty("PluginRuntimeReducedMotion",false);
    const bool opaque=condition.contains("opaque");
    window->setProperty("PluginRuntimeReducedTransparency",opaque);
    app->begin(banner);
    wait(950);
    std::cout << "FIRST " << condition.toStdString() << " ready=" << window->width() << "x" << window->height()
              << " renderer=" << banner->property("PluginRuntimeStartRenderer").toString().toStdString()
              << " text=" << editor->palette().color(QPalette::Text).name().toStdString() << std::endl;
    // 仅观察插件设置的布局，无外部启用、禁用、预热或录屏。
    const QStringList panels={"LoomAiPolicyPanel","LoomAiModelPanel","LoomAiVoicePanel",
                              "LoomAiSidebar","LoomAiUserQuestion"};
    for (const auto& name : panels) {
        auto* panel=view->findChild<QFrame*>(name);
        if (!panel || !panel->layout() || !panel->isHidden())
            throw std::runtime_error("missing hidden panel " + name.toStdString());
        if (panel->layout()->isEnabled())
            throw std::runtime_error("layout already active " + name.toStdString());
    }
    for (int trial=1;trial<=3;++trial) {
        if (trial>1) app->begin(banner);
        wait(480);
        const auto click=app->now();
        drawer->click();
        const auto clicked=app->now();
        wait(1310);
        if (!view->isVisible() || !editor->isVisible()) throw std::runtime_error("missing open view");
        app->summarize(click,clicked,condition,trial);
        if (trial==1) {
            for (const auto& name : panels) {
                auto* panel=view->findChild<QFrame*>(name);
                if (!panel->isHidden() || panel->layout()->isEnabled() || !panel->layout()->geometry().isEmpty())
                    throw std::runtime_error("layout before use " + name.toStdString());
            }
            const QStringList buttons={"LoomAiPolicy","LoomAiModel","LoomAiMic","LoomAiSessionsToggle"};
            for (int i=0;i<buttons.size();++i) {
                auto* button=view->findChild<QPushButton*>(buttons[i]);
                auto* panel=view->findChild<QFrame*>(panels[i]);
                if (!button || !button->isEnabled() || !button->isVisible() || !panel->isHidden())
                    throw std::runtime_error("missing control " + buttons[i].toStdString());
                app->begin(banner);
                wait(160);
                const auto begin=app->now();
                button->click();
                const auto end=app->now();
                wait(470);
                if (!panel->isVisible() || panel->size().isEmpty() || !panel->layout()->isEnabled())
                    throw std::runtime_error("inactive " + panels[i].toStdString());
                app->summarize(begin,end,condition+"-"+buttons[i],1);
                button->click();
                wait(480);
                if (!panel->isHidden()) throw std::runtime_error("still visible "+panels[i].toStdString());
            }
        }
        drawer->click();
        wait(500);
        if (view->isVisible()) throw std::runtime_error("unexpected open view");
    }
    const auto old=window->size();
    app->begin(banner);
    wait(310);
    const auto begin=app->now();
    window->resize(old.width()-112,old.height()-80);
    const auto end=app->now();
    wait(820);
    app->summarize(begin,end,condition+"-resize",4);
    std::cout << "SCALE state=" << condition.toStdString() << " ratio=" << window->devicePixelRatioF()
              << " before=" << old.width() << "x" << old.height()
              << " after=" << window->width() << "x" << window->height() << std::endl;
}
} // namespace
