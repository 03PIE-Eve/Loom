/** @file host_controls.hpp
 * @brief 仅依赖宿主和 Qt 的托盘、插件诊断与无托盘恢复窗口。
 */
#pragma once
#include "workbench.hpp"
#include "workspace_extension_contract.hpp"
#include <plugin_runtime/module/manager.hpp>
#include <QApplication>
#include <QPointer>
#include <QDialog>
#include <QLabel>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

namespace plugin_runtime::workbench {
/** @brief 与工作台同寿命的恢复入口。桌面和日志均可缺失，诊断只读取宿主值快照。 */
class HostControls final : public QDialog {
public:
    /** @brief 创建托盘命令及同等的窗口按钮，窗口关闭不会绕过宿主退出流程。 */
    HostControls(Workbench& host, std::function<void()> open, std::function<void()> restart,
                 std::function<void()> quit)
        : host_(host), open_(std::move(open))
    {
        setObjectName(QStringLiteral("WorkbenchHostControls"));
        setWindowTitle(QApplication::applicationDisplayName() + " · " + startupText("startup.diagnostics"));
        auto* layout = new QVBoxLayout(this);
        status_ = new QLabel(this);
        status_->setTextFormat(Qt::PlainText);
        status_->setWordWrap(true);
        layout->addWidget(status_);
        report_ = new QPlainTextEdit(this);
        report_->setReadOnly(true);
        report_->setObjectName(QStringLiteral("WorkbenchHostReport"));
        layout->addWidget(report_);
        cancel_ = new QPushButton(startupText("startup.cancelOperation"), this);
        cancel_->setObjectName(QStringLiteral("WorkbenchCancelPendingOperation"));
        cancel_->hide();
        layout->addWidget(cancel_);
        connect(cancel_, &QPushButton::clicked, this, [this] {
            if (!available()) return;
            const auto operation = host_.activeOperation();
            if (!operation || operation->id != displayedOperation_) {
                refresh();
                return;
            }
            const bool requested = host_.lifecycle()->cancel(displayedOperation_).hasValue();
            status_->setText(requested ? startupText("startup.cancelOperationRequested")
                                       : startupText("startup.cancelOperationUnavailable"));
            cancel_->setEnabled(false);
            refresh();
        });
        auto* openButton = new QPushButton(startupText("startup.openDesktop"), this);
        layout->addWidget(openButton);
        const auto requestOpen = [this] { if (available()) open_(); };
        connect(openButton, &QPushButton::clicked, this, requestOpen);
        menu_.addAction(openButton->text(), this, requestOpen);
        menu_.addAction(startupText("startup.diagnostics"), this, [this] { present(); });
        manager_ = new QPushButton(this);
        logs_ = new QPushButton(this);
        layout->addWidget(manager_);
        layout->addWidget(logs_);
        connect(manager_, &QPushButton::clicked, this, [this] {
            if (available()) monitor(host_.extensionControls() ? host_.stopWorkspaceExtensions() : host_.resumeWorkspaceExtensions());
        });
        connect(logs_, &QPushButton::clicked, this, [this] {
            if (available()) monitor(host_.logsOnline() ? host_.stopLogs() : host_.resumeLogs());
        });
        auto* restartButton = new QPushButton(startupText("startup.restart"), this);
        auto* quitButton = new QPushButton(startupText("startup.quit"), this);
        layout->addWidget(restartButton);
        layout->addWidget(quitButton);
        connect(restartButton, &QPushButton::clicked, this, restart);
        connect(quitButton, &QPushButton::clicked, this, quit);
        menu_.addSeparator();
        menu_.addAction(restartButton->text(), this, restart);
        menu_.addAction(quitButton->text(), this, quit);
        auto icon = QApplication::windowIcon();
        if (icon.isNull()) icon = style()->standardIcon(QStyle::SP_ComputerIcon);
        tray_.setIcon(icon);
        tray_.setToolTip(QApplication::applicationDisplayName());
        tray_.setContextMenu(&menu_);
        connect(&tray_, &QSystemTrayIcon::activated, this, [requestOpen](QSystemTrayIcon::ActivationReason reason) {
            if (reason == QSystemTrayIcon::DoubleClick) requestOpen();
        });
        if (QSystemTrayIcon::isSystemTrayAvailable()) tray_.show();
        connect(&poll_, &QTimer::timeout, this, [this] {
            if (!available()) return;
            if (!isVisible() && !accessible() && (host_.desktopDetached() || host_.activeOperation().has_value()))
                present();
            else if (isVisible()) refresh();
        });
        poll_.start(1000);
        resize(480, 400);
    }

    /** @brief 首次转入后台给出提示；托盘不可用时始终保留可见的恢复入口。 */
    void background()
    {
        status_->setText(startupText("startup.background"));
        if (!accessible()) present();
        else if (!reminded_) {
            if (QSystemTrayIcon::supportsMessages())
                tray_.showMessage(QApplication::applicationDisplayName(), status_->text(), QSystemTrayIcon::Information);
            else present();
            reminded_ = true;
        }
    }

    /** @brief 恢复桌面后退出最小界面，清除上次操作反馈。 */
    void restored()
    {
        status_->clear();
        hide();
    }

    /** @brief 独立显示可重试故障，即使没有日志服务也能看见。 */
    void failure(const ErrorInfo& error)
    {
        status_->setText(startupText("startup.errorCode").arg(QString::fromStdString(error.message))
                         .arg(static_cast<int>(error.code)));
        present();
    }

protected:
    /** @brief 无托盘且桌面已卸下时，Esc 和窗口关闭均不得隐藏最后一个入口。 */
    void reject() override
    {
        if (!host_.desktopDetached() || accessible()) hide();
    }

private:
    /** @brief 关闭期间不再读取 Kernel 或调用产品角色。 */
    bool available() const { return host_.closePhase() == ClosePhase::Open && host_.kernel && host_.session; }
    /** @brief 运行中托盘也可能被系统移除。 */
    bool accessible() const { return tray_.isVisible() && QSystemTrayIcon::isSystemTrayAvailable(); }
    /** @brief 恢复操作不会更换当前桌面或重新应用工作区目标。 */
    void monitor(const Task<void>& operation)
    {
        manager_->setEnabled(false);
        logs_->setEnabled(false);
        const auto delivered = operation.thenOn(host_.scheduler, [self = QPointer<HostControls>(this)](const Result<void>& result) {
            if (!self) return;
            self->manager_->setEnabled(true);
            self->logs_->setEnabled(true);
            if (!self->available()) return;
            if (!result.hasValue()) self->failure(result.error());
            else { self->status_->clear(); self->refresh(); }
        });
        plugin_runtime::detail::TaskAccess::observe(delivered, [](Task<void>::Snapshot receipt) {
            if (!receipt->hasValue()) qWarning("Host control result delivery failed.");
        });
    }
    /** @brief 仅在用户需要诊断或恢复时置前窗口。 */
    void present()
    {
        if (!available()) return;
        refresh();
        showNormal();
        raise();
        activateWindow();
    }
    /** @brief 展示所选工作区的修订、根实例状态和错误码，不将原始业务数据写入诊断。 */
    void refresh()
    {
        manager_->setText(host_.extensionControls() ? startupText("startup.stopManager") : startupText("startup.resumeManager"));
        logs_->setText(host_.logsOnline() ? startupText("startup.stopLogs") : startupText("startup.resumeLogs"));
        const auto snapshot = host_.kernel->snapshot(KernelView::Tree);
        const auto session = host_.session->snapshot();
        if (!snapshot.hasValue() || !session.hasValue()) {
            report_->setPlainText(startupText("startup.diagnosticsUnavailable"));
            return;
        }
        const auto& state = snapshot.value();
        const auto faults = std::count_if(state.instances.begin(), state.instances.end(),
                                          [](const auto& row) { return row.quarantined; });
        QStringList lines{startupText("startup.runtimeState").arg(session.value().store.desiredRevision)
                          .arg(state.runtimes).arg(state.instances.size()).arg(state.limits.maximumInstances)
                          .arg(faults)};
        const auto generations = module::ModuleManager{}.snapshot();
        if (generations.hasValue()) {
            const auto& catalog = generations.value();
            const auto used = std::count_if(catalog.begin(), catalog.end(), [](const auto& item) {
                return item.state != module::ModuleState::Unloaded;
            });
            constexpr auto limit = module::ModuleManager::generationLimit;
            const auto remaining = limit - used;
            lines.append(startupText("startup.generationCapacity").arg(used).arg(limit).arg(remaining));
            if (remaining <= 8) lines.append(startupText("startup.generationWarning"));
        } else lines.append(startupText("startup.capacityUnavailable"));
        if (const auto current = host_.activeOperation()) {
            if (current->id != displayedOperation_) cancel_->setEnabled(true);
            displayedOperation_ = current->id;
            const auto label = current->phase == host::Phase::Waiting ? startupText("startup.operationWaiting")
                                                                      : startupText("startup.operationApplying");
            lines.append(startupText("startup.operationProgress").arg(label.arg(
                QString::fromStdString(current->request.moduleId))));
            cancel_->show();
        } else {
            displayedOperation_ = {};
            cancel_->hide();
        }
        for (const auto& row : state.instances) {
            const auto name = std::find_if(state.names.begin(), state.names.end(), [&](const auto& entry) {
                return entry.id == row.runtime;
            });
            const auto label = name == state.names.end() ? QString::number(row.runtime.value()) : QString::fromStdString(name->name);
            auto line = QStringLiteral("%1  #%2  ·  %3").arg(label).arg(row.instance.value()).arg(stateName(row.state));
            if (row.parent.valid()) line = startupText("startup.childOf").arg(line).arg(row.parent.value());
            if (row.quarantined) line = startupText("startup.quarantined").arg(line);
            if (row.failure) line = startupText("startup.errorCode").arg(line).arg(static_cast<int>(row.failure->code));
            lines.append(line);
        }
        const auto text = lines.join('\n');
        if (report_->toPlainText() != text) report_->setPlainText(text);
    }
    /** @brief 将内核状态映射为只读诊断名称。 */
    static QString stateName(InstanceState state)
    {
        switch (state) {
        case InstanceState::Pending: return QStringLiteral("Pending");
        case InstanceState::Loading: return QStringLiteral("Loading");
        case InstanceState::Active: return QStringLiteral("Active");
        case InstanceState::Unloading: return QStringLiteral("Unloading");
        case InstanceState::Failed: return QStringLiteral("Failed");
        case InstanceState::Disposed: return QStringLiteral("Disposed");
        }
        return QStringLiteral("Unknown");
    }

    Workbench& host_;
    std::function<void()> open_;
    QMenu menu_;
    QSystemTrayIcon tray_;
    QTimer poll_;
    QLabel* status_ = nullptr;
    QPlainTextEdit* report_ = nullptr;
    QPushButton* cancel_ = nullptr;
    QPushButton* manager_ = nullptr;
    QPushButton* logs_ = nullptr;
    OperationId displayedOperation_;
    bool reminded_ = false;
};
} // namespace plugin_runtime::workbench
