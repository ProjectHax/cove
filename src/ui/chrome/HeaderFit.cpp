#include "ui/chrome/HeaderFit.hpp"

#include <QApplication>
#include <QEvent>
#include <QHeaderView>
#include <QPointer>

namespace cove {

void HeaderFitter::install() {
    static QPointer<HeaderFitter> fitter;
    if (!fitter && qApp) {
        fitter = new HeaderFitter;
        fitter->setParent(qApp);
        qApp->installEventFilter(fitter);
    }
}

void HeaderFitter::fit(QHeaderView* h) {
    if (!h || h->orientation() != Qt::Horizontal)
        return;
    const int last = h->count() - 1;
    for (int i = 0; i < h->count(); ++i) {
        if (h->isSectionHidden(i) ||
            h->sectionResizeMode(i) == QHeaderView::Stretch ||
            h->sectionResizeMode(i) == QHeaderView::ResizeToContents) {
            continue;
        }
        if (i == last && h->stretchLastSection())
            continue;
        const int need = h->sectionSizeHint(i) + 4;
        if (h->sectionSize(i) < need)
            h->resizeSection(i, need);
    }
}

bool HeaderFitter::eventFilter(QObject* o, QEvent* e) {
    switch (e->type()) {
        case QEvent::Show:
        case QEvent::FontChange:
        case QEvent::StyleChange:
            if (auto* h = qobject_cast<QHeaderView*>(o)) {
                if (e->type() != QEvent::Show || !h->property("coveFitted").toBool()) {
                    h->setProperty("coveFitted", true);
                    fit(h);
                }
            }
            break;
        default:
            break;
    }
    return QObject::eventFilter(o, e);
}

} // namespace cove
