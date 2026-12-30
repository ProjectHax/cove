#pragma once

#include "core/models/Bookmark.hpp"
#include "core/models/Connection.hpp"

#include <QWidget>

class QLineEdit;
class QVBoxLayout;

namespace cove {

// Rich landing view shown in empty or newly opened remote tabs. Provides an
// inline Quick-Connect URL bar plus clickable cards for saved & recent servers.
class QuickConnectHub : public QWidget {
    Q_OBJECT

public:
    explicit QuickConnectHub(QWidget* parent = nullptr);

    // Parse a quick-connect string like "sftp://user@host:2222/var/www" or
    // "user@host" into ConnectionParams. Sets needsDialog = true when extra
    // authentication fields (password/key/S3 credentials) should be confirmed.
    static bool parseUrl(const QString& input, ConnectionParams& out, bool& needsDialog);

    void focusInput();

public Q_SLOTS:
    void refreshBookmarks();

Q_SIGNALS:
    void quickConnectRequested(const ConnectionParams& params, bool openDialog);
    void fullConnectionDialogRequested();
    void bookmarkConnectRequested(const Bookmark& bookmark);
    void newBookmarkRequested();
    void importBookmarksRequested();

private Q_SLOTS:
    void onQuickConnect();

private:
    void setupUi();

    QLineEdit* urlEdit_ = nullptr;
    QWidget* bookmarksContainer_ = nullptr;
    QVBoxLayout* bookmarksListLayout_ = nullptr;
};

} // namespace cove
