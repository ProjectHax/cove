#include <QAbstractButton>
#include <QDir>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTreeView>
#include <QtTest>

#include "core/models/Bookmark.hpp"
#include "managers/BookmarkManager.hpp"
#include "ui/widgets/BookmarkDialog.hpp"
#include "ui/widgets/BookmarkSidebar.hpp"

using namespace cove;

// Widget-level coverage for local-folder bookmarks: the "Local Folder" page of
// the bookmark dialog and how the sidebar lists, filters, and activates them.
class TestBookmarkUi : public QObject {
    Q_OBJECT

private:
    static QPushButton* buttonWithText(QWidget* root, const QString& text) {
        const auto buttons = root->findChildren<QPushButton*>();
        for (QPushButton* b : buttons) {
            if (b->text().trimmed() == text)
                return b;
        }
        return nullptr;
    }

    static QLineEdit* editWithPlaceholder(QWidget* root, const QString& placeholder) {
        const auto edits = root->findChildren<QLineEdit*>();
        for (QLineEdit* e : edits) {
            if (e->placeholderText() == placeholder)
                return e;
        }
        return nullptr;
    }

    static QLineEdit* localFolderEdit(QWidget* dlg) {
        return editWithPlaceholder(dlg, QStringLiteral("Path to a folder on this computer"));
    }

    static QLineEdit* hostEdit(QWidget* dlg) {
        return editWithPlaceholder(dlg, QStringLiteral("hostname or IP address"));
    }

    QTemporaryDir tempEnv_;

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(tempEnv_.isValid());
        qputenv("XDG_CONFIG_HOME", tempEnv_.filePath(QStringLiteral("config")).toUtf8());
        qputenv("XDG_DATA_HOME", tempEnv_.filePath(QStringLiteral("data")).toUtf8());
        qputenv("XDG_CACHE_HOME", tempEnv_.filePath(QStringLiteral("cache")).toUtf8());
        QVERIFY(QDir().mkpath(tempEnv_.filePath(QStringLiteral("projects/site"))));
    }

    void testDialogLocalFolderPageValidatesAndBuildsBookmark() {
        BookmarkDialog dlg;
        QPushButton* localNav = buttonWithText(&dlg, QStringLiteral("Local Folder"));
        QPushButton* save = buttonWithText(&dlg, QStringLiteral("Save"));
        QLineEdit* folderEdit = localFolderEdit(&dlg);
        QLineEdit* host = hostEdit(&dlg);
        auto* errorBanner = dlg.findChild<QLabel*>(QStringLiteral("errorBanner"));
        QVERIFY(localNav && save && folderEdit && host && errorBanner);

        // A new bookmark starts on a server page
        QVERIFY(host->isVisibleTo(&dlg));
        QVERIFY(!folderEdit->isVisibleTo(&dlg));
        QCOMPARE(dlg.bookmark().kind(), Bookmark::Kind::Remote);

        // Choosing "Local Folder" swaps the server/credential cards for the folder card
        localNav->click();
        QVERIFY(folderEdit->isVisibleTo(&dlg));
        QVERIFY(!host->isVisibleTo(&dlg));
        const auto checks = dlg.findChildren<QAbstractButton*>();
        for (QAbstractButton* b : checks) {
            if (b->text().contains(QStringLiteral("keyring")))
                QVERIFY(!b->isVisibleTo(&dlg));
        }

        // Empty, relative, and missing folders are rejected with a visible message
        save->click();
        QCOMPARE(dlg.result(), static_cast<int>(QDialog::Rejected));
        QVERIFY(!errorBanner->isHidden());

        folderEdit->setText(QStringLiteral("projects/site"));
        save->click();
        QCOMPARE(dlg.result(), static_cast<int>(QDialog::Rejected));
        QVERIFY(!errorBanner->isHidden());

        folderEdit->setText(tempEnv_.filePath(QStringLiteral("projects/missing")));
        save->click();
        QCOMPARE(dlg.result(), static_cast<int>(QDialog::Rejected));
        QVERIFY(errorBanner->text().contains(QStringLiteral("does not exist")));

        // A real folder is accepted and normalized
        folderEdit->setText(tempEnv_.filePath(QStringLiteral("projects/site")) + QStringLiteral("/"));
        save->click();
        QCOMPARE(dlg.result(), static_cast<int>(QDialog::Accepted));

        const Bookmark bm = dlg.bookmark();
        QVERIFY(bm.isLocalFolder());
        QCOMPARE(bm.localPath(), QDir::cleanPath(tempEnv_.filePath(QStringLiteral("projects/site"))));
        QCOMPARE(bm.displayName(), QStringLiteral("site"));
        QVERIFY(bm.host().isEmpty());
        QVERIFY(bm.password().isEmpty());
        QVERIFY(!bm.savePassword());
    }

    void testDialogSwitchingBackToProtocolRestoresServerPage() {
        BookmarkDialog dlg;
        QPushButton* localNav = buttonWithText(&dlg, QStringLiteral("Local Folder"));
        QPushButton* ftpNav = buttonWithText(&dlg, QStringLiteral("FTP"));
        QVERIFY(localNav && ftpNav);

        localNav->click();
        ftpNav->click();

        QVERIFY(hostEdit(&dlg)->isVisibleTo(&dlg));
        QVERIFY(!localFolderEdit(&dlg)->isVisibleTo(&dlg));
        const Bookmark bm = dlg.bookmark();
        QCOMPARE(bm.kind(), Bookmark::Kind::Remote);
        QCOMPARE(bm.protocol(), Protocol::FTP);
        QCOMPARE(bm.port(), defaultPort(Protocol::FTP));
    }

    void testDialogEditsLocalFolderBookmarkInPlace() {
        Bookmark original = Bookmark::localFolder(tempEnv_.filePath(QStringLiteral("projects/site")),
                                                  QStringLiteral("Client Site"));
        original.setSortOrder(7);

        BookmarkDialog dlg;
        dlg.setBookmark(original);

        QPushButton* localNav = buttonWithText(&dlg, QStringLiteral("Local Folder"));
        QVERIFY(localNav && localNav->isChecked());
        QVERIFY(localFolderEdit(&dlg)->isVisibleTo(&dlg));
        QVERIFY(!hostEdit(&dlg)->isVisibleTo(&dlg));
        QCOMPARE(Bookmark::normalizeLocalPath(localFolderEdit(&dlg)->text()), original.localPath());
        QCOMPARE(dlg.windowTitle(), QStringLiteral("Edit Bookmark"));

        buttonWithText(&dlg, QStringLiteral("Save"))->click();
        QCOMPARE(dlg.result(), static_cast<int>(QDialog::Accepted));

        const Bookmark edited = dlg.bookmark();
        QCOMPARE(edited.id(), original.id());
        QVERIFY(edited.isLocalFolder());
        QCOMPARE(edited.name(), QStringLiteral("Client Site"));
        QCOMPARE(edited.localPath(), original.localPath());
        QCOMPARE(edited.sortOrder(), 7);
    }

    void testDialogKeepsUnavailableFolderWhenUnchanged() {
        // e.g. a bookmark on an unmounted drive: renaming it must still be possible
        const Bookmark offline = Bookmark::localFolder(
            tempEnv_.filePath(QStringLiteral("unmounted/drive")), QStringLiteral("Backup Drive"));

        BookmarkDialog dlg;
        dlg.setBookmark(offline);
        buttonWithText(&dlg, QStringLiteral("Save"))->click();
        QCOMPARE(dlg.result(), static_cast<int>(QDialog::Accepted));
        QCOMPARE(dlg.bookmark().localPath(), offline.localPath());

        // ...but pointing it at a different missing folder is still rejected
        BookmarkDialog dlg2;
        dlg2.setBookmark(offline);
        localFolderEdit(&dlg2)->setText(tempEnv_.filePath(QStringLiteral("unmounted/other")));
        buttonWithText(&dlg2, QStringLiteral("Save"))->click();
        QCOMPARE(dlg2.result(), static_cast<int>(QDialog::Rejected));
    }

    void testSidebarListsFiltersAndActivatesLocalFolders() {
        BookmarkManager& mgr = BookmarkManager::instance();
        const Bookmark local = Bookmark::localFolder(tempEnv_.filePath(QStringLiteral("projects/site")));
        Bookmark remote(QStringLiteral("Web Cluster"), Protocol::SFTP, QStringLiteral("web.example.com"));
        remote.setUsername(QStringLiteral("deploy"));
        QVERIFY(mgr.addBookmark(remote).isOk());
        QVERIFY(mgr.addBookmark(local).isOk());

        BookmarkSidebar sidebar;
        auto* tree = sidebar.findChild<QTreeView*>(QStringLiteral("sidebarTree"));
        auto* filter = sidebar.findChild<QLineEdit*>(QStringLiteral("filterEdit"));
        QVERIFY(tree && filter);
        QCOMPARE(tree->model()->rowCount(), 2);

        // Selecting by id lands on the local bookmark
        sidebar.selectBookmark(local.id());
        auto current = sidebar.bookmarkAt(sidebar.currentIndex());
        QVERIFY(current.has_value());
        QCOMPARE(current->id(), local.id());
        QVERIFY(current->isLocalFolder());

        // Unknown ids leave the selection alone
        sidebar.selectBookmark(QUuid::createUuid());
        QCOMPARE(sidebar.bookmarkAt(sidebar.currentIndex())->id(), local.id());

        // Activating it is reported like any other bookmark
        QSignalSpy activated(&sidebar, &BookmarkSidebar::bookmarkActivated);
        QSignalSpy selected(&sidebar, &BookmarkSidebar::bookmarkSelected);
        Q_EMIT tree->activated(tree->currentIndex());
        QCOMPARE(activated.count(), 1);
        QCOMPARE(selected.count(), 1);
        QVERIFY(selected.at(0).at(0).value<Bookmark>().isLocalFolder());

        // Filter matches the folder name, its path, and the "local" badge...
        filter->setText(QStringLiteral("site"));
        QCOMPARE(tree->model()->rowCount(), 1);
        filter->setText(QStringLiteral("projects"));
        QCOMPARE(tree->model()->rowCount(), 1);
        filter->setText(QStringLiteral("local"));
        QCOMPARE(tree->model()->rowCount(), 1);
        // ...and server bookmarks still match on host
        filter->setText(QStringLiteral("web.example"));
        QCOMPARE(tree->model()->rowCount(), 1);
        filter->setText(QStringLiteral("no-such-bookmark"));
        QCOMPARE(tree->model()->rowCount(), 0);
        filter->clear();
        QCOMPARE(tree->model()->rowCount(), 2);
    }
};

QTEST_MAIN(TestBookmarkUi)
#include "TestBookmarkUi.moc"
