#pragma once

#include <plugin_runtime/result.hpp>
#include <QByteArray>
#include <QString>
#include <functional>
#include <memory>

namespace plugin_runtime::workbench {
struct GitHubAccountStatus {
    enum class State { Unavailable, Disconnected, Authorizing, Connected };
    State state = State::Unavailable;
    QString login, userCode, error;
};

/** Optional GitHub account connection on the scoped workspace extension session. */
class GitHubAccountService {
public:
    virtual ~GitHubAccountService() = default;
    virtual GitHubAccountStatus gitHubAccountStatus() const = 0;
    // Admits the attempt. The service owns it and publishes the outcome in the status.
    virtual Result<void> beginGitHubLogin() = 0;
    virtual void cancelGitHubLogin() = 0;
    virtual Result<void> disconnectGitHub() = 0;
    virtual std::shared_ptr<void> observeGitHubAccount(std::function<void()> changed) = 0;
};

struct GitHubAccountProfile {
    QByteArray avatar;
    QString pendingLogin;
    QByteArray pendingAvatar;
};

/** Account selection is optional so existing desktops can still complete device authorization. */
class GitHubAccountServiceV2 : public GitHubAccountService {
public:
    virtual GitHubAccountProfile gitHubAccountProfile() const = 0;
    virtual Result<void> beginGitHubAccountSelection() = 0;
    virtual Result<void> confirmGitHubAccount() = 0;
};
}
