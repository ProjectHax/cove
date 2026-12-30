#include "ui/widgets/RemoteSessionTabs.hpp"

#include "core/utils/ThemeManager.hpp"
#include "managers/ConnectionManager.hpp"
#include "ui/theme/IconProvider.hpp"
#include "ui/widgets/FileBrowserPane.hpp"
#include "ui/widgets/QuickConnectHub.hpp"

#include <QTabBar>
#include <QToolButton>

namespace cove {

RemoteSessionTabs::RemoteSessionTabs(QWidget* parent)
    : QTabWidget(parent)
{
    setObjectName(QStringLiteral("remoteTabs"));
    setDocumentMode(true);
    setTabsClosable(true);
    setMovable(true);
    setUsesScrollButtons(true);
    tabBar()->setExpanding(false);
    tabBar()->setElideMode(Qt::ElideRight);

    auto* addBtn = new QToolButton(this);
    addBtn->setObjectName(QStringLiteral("iconBtn"));
    addBtn->setIcon(icons::themed(QStringLiteral("plus")));
    addBtn->setIconSize(QSize(15, 15));
    addBtn->setToolTip(tr("New connection tab (Ctrl+T)"));
    addBtn->setFocusPolicy(Qt::NoFocus);
    connect(addBtn, &QToolButton::clicked, this, &RemoteSessionTabs::openNewConnectTab);
    setCornerWidget(addBtn, Qt::TopRightCorner);

    connect(this, &QTabWidget::tabCloseRequested, this, &RemoteSessionTabs::onTabCloseRequested);
    connect(this, &QTabWidget::currentChanged, this, &RemoteSessionTabs::onCurrentTabChanged);
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this](bool) {
        const QIcon dot = icons::statusDot(ThemeManager::instance().successColor(), 8);
        for (FileBrowserPane* pane : sessions_) {
            const int idx = indexOf(pane);
            if (idx >= 0)
                setTabIcon(idx, dot);
        }
    });

    openNewConnectTab();
}

QuickConnectHub* RemoteSessionTabs::createHubTab() {
    auto* hub = new QuickConnectHub(this);
    connect(hub, &QuickConnectHub::quickConnectRequested,
            this, &RemoteSessionTabs::quickConnectRequested);
    connect(hub, &QuickConnectHub::fullConnectionDialogRequested,
            this, &RemoteSessionTabs::fullConnectionDialogRequested);
    connect(hub, &QuickConnectHub::bookmarkConnectRequested,
            this, &RemoteSessionTabs::bookmarkConnectRequested);
    connect(hub, &QuickConnectHub::newBookmarkRequested,
            this, &RemoteSessionTabs::newBookmarkRequested);
    connect(hub, &QuickConnectHub::importBookmarksRequested,
            this, &RemoteSessionTabs::importBookmarksRequested);
    return hub;
}

void RemoteSessionTabs::openNewConnectTab() {
    // If an existing QuickConnectHub tab is already active, focus it.
    if (auto* existing = qobject_cast<QuickConnectHub*>(currentWidget())) {
        existing->focusInput();
        return;
    }
    auto* hub = createHubTab();
    const int idx = addTab(hub, icons::themed(QStringLiteral("connect"), true), tr("New Connection"));
    setCurrentIndex(idx);
    hub->focusInput();
}

void RemoteSessionTabs::openSession(const ConnectionId& id) {
    if (sessions_.contains(id)) {
        setCurrentWidget(sessions_.value(id));
        return;
    }

    auto connOpt = ConnectionManager::instance().getConnection(id);
    auto handler = ConnectionManager::instance().getHandler(id);
    if (!connOpt || !handler)
        return;

    auto* pane = new FileBrowserPane(FileBrowserPane::Remote, this);
    pane->setShowHidden(showHidden_);
    pane->setConnectionInfo(*connOpt);
    pane->setHandler(handler);

    connect(pane, &FileBrowserPane::pathChanged, this, [this, pane](const QString& path) {
        if (currentWidget() == pane)
            Q_EMIT pathChanged(path);
    });
    connect(pane, &FileBrowserPane::uploadRequested,
            this, &RemoteSessionTabs::uploadRequested);
    connect(pane, &FileBrowserPane::downloadSelectedRequested,
            this, &RemoteSessionTabs::downloadSelectedRequested);
    connect(pane, &FileBrowserPane::statusMessage,
            this, &RemoteSessionTabs::statusMessage);
    connect(pane, &FileBrowserPane::disconnectRequested, this, [id]() {
        ConnectionManager::instance().disconnect(id);
    });

    sessions_.insert(id, pane);

    const QString proto = protocolToString(connOpt->protocol()).toUpper();
    const QString titleTarget = connOpt->host().isEmpty() ? connOpt->displayName() : connOpt->host();
    const QString label = QStringLiteral("%1 · %2").arg(proto, titleTarget);
    const QIcon dot = icons::statusDot(ThemeManager::instance().successColor(), 8);

    // Replace current QuickConnectHub tab in place for a clean transition.
    int insertIdx = -1;
    if (auto* hub = qobject_cast<QuickConnectHub*>(currentWidget())) {
        const int cur = currentIndex();
        removeTab(cur);
        hub->deleteLater();
        insertIdx = insertTab(cur, pane, dot, label);
    } else {
        insertIdx = addTab(pane, dot, label);
    }

    setTabToolTip(insertIdx, QStringLiteral("%1 — %2").arg(proto, connOpt->displayName()));
    setCurrentIndex(insertIdx);
    Q_EMIT activeSessionChanged(id);
}

void RemoteSessionTabs::closeSession(const ConnectionId& id) {
    auto it = sessions_.find(id);
    if (it == sessions_.end())
        return;

    FileBrowserPane* pane = it.value();
    sessions_.erase(it);

    const int idx = indexOf(pane);
    if (idx >= 0)
        removeTab(idx);
    pane->setHandler(nullptr);
    pane->deleteLater();

    if (count() == 0)
        openNewConnectTab();
    else
        Q_EMIT activeSessionChanged(activeConnectionId());
}

void RemoteSessionTabs::closeCurrentTab() {
    if (currentIndex() >= 0)
        onTabCloseRequested(currentIndex());
}

void RemoteSessionTabs::onTabCloseRequested(int index) {
    QWidget* w = widget(index);
    if (!w)
        return;

    const ConnectionId id = sessionIdForWidget(w);
    if (!id.isNull()) {
        // Disconnect notifies ConnectionManager::connectionClosed -> closeSession()
        ConnectionManager::instance().disconnect(id);
        return;
    }

    if (count() > 1) {
        removeTab(index);
        w->deleteLater();
    }
}

void RemoteSessionTabs::onCurrentTabChanged(int) {
    Q_EMIT activeSessionChanged(activeConnectionId());
}

FileBrowserPane* RemoteSessionTabs::activeRemotePane() const {
    return qobject_cast<FileBrowserPane*>(currentWidget());
}

ConnectionId RemoteSessionTabs::activeConnectionId() const {
    return sessionIdForWidget(currentWidget());
}

bool RemoteSessionTabs::hasActiveSession() const {
    return activeRemotePane() != nullptr;
}

void RemoteSessionTabs::setShowHidden(bool show) {
    showHidden_ = show;
    for (FileBrowserPane* pane : sessions_) {
        pane->setShowHidden(show);
    }
}

void RemoteSessionTabs::refreshActive() {
    if (FileBrowserPane* pane = activeRemotePane())
        pane->refresh();
}

int RemoteSessionTabs::indexOfSession(const ConnectionId& id) const {
    auto it = sessions_.find(id);
    return (it != sessions_.end()) ? indexOf(it.value()) : -1;
}

ConnectionId RemoteSessionTabs::sessionIdForWidget(QWidget* w) const {
    for (auto it = sessions_.cbegin(); it != sessions_.cend(); ++it) {
        if (it.value() == w)
            return it.key();
    }
    return {};
}

} // namespace cove
