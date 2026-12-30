#pragma once

#include <QObject>

class QHeaderView;

namespace cove {

// Ensures every table/tree column header is at least wide enough to display its
// title and sort indicator for the active font and DPI scale.
class HeaderFitter : public QObject {
    Q_OBJECT

public:
    static void install();
    static void fit(QHeaderView* header);

protected:
    bool eventFilter(QObject* o, QEvent* e) override;
};

} // namespace cove
