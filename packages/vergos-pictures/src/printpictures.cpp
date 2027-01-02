#include "printpictures.h"
#include "imagefile.h"
#include "printdialog.h"

#include <QBoxLayout>
#include <QComboBox>
#include <QCoreApplication>
#include <QFileInfo>
#include <QHash>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPrintPreviewWidget>
#include <QPrinter>
#include <QWindow>

#include <cmath>

namespace
{
QString tr(const char *text)
{
    return QCoreApplication::translate("PrintPictures", text);
}

struct Size {
    enum Way { Fit, Fill, Paper } way;
    // Centimetres, long side first.
    double length = 0;
    double width = 0;
};

const QList<Size> sizes{{Size::Fit}, {Size::Fill}, {Size::Paper, 15, 10}, {Size::Paper, 18, 13}, {Size::Paper, 25, 20}, {Size::Paper, 9, 6.5}};

void drawPage(QPainter &painter, const QImage &image, const Size &size, int resolution)
{
    const QRectF paper = painter.viewport();
    QRectF room = paper;
    if (size.way == Size::Paper) {
        const double dots = resolution / 2.54;
        QSizeF wanted(size.length * dots, size.width * dots);
        if (image.height() > image.width()) {
            wanted.transpose();
        }
        // A size larger than the sheet is brought down to it, whole.
        if (wanted.width() > paper.width() || wanted.height() > paper.height()) {
            wanted.scale(paper.size(), Qt::KeepAspectRatio);
        }
        room = QRectF(paper.center() - QPointF(wanted.width() / 2, wanted.height() / 2), wanted);
    }
    const QSizeF own(image.size());
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    if (size.way == Size::Fit) {
        const QSizeF fitted = own.scaled(room.size(), Qt::KeepAspectRatio);
        painter.drawImage(QRectF(room.center() - QPointF(fitted.width() / 2, fitted.height() / 2), fitted), image);
        return;
    }
    // Fills its place, with what sticks out left off evenly.
    const QSizeF part = room.size().scaled(own, Qt::KeepAspectRatio);
    painter.drawImage(room, image, QRectF(QPointF((own.width() - part.width()) / 2, (own.height() - part.height()) / 2), part));
}
}

void PrintPictures::run(const QStringList &paths, QQuickWindow *window)
{
    if (paths.isEmpty()) {
        return;
    }
    QPrinter printer(QPrinter::HighResolution);
    const QString name = QFileInfo(paths.first()).completeBaseName();
    printer.setDocName(paths.size() == 1 ? name : tr("Pictures"));
    const QImage first = ImageFile::read(paths.first(), QSize(1200, 1200));
    printer.setPageOrientation(first.width() > first.height() ? QPageLayout::Landscape : QPageLayout::Portrait);

    PrintDialog dialog(&printer);
    dialog.setWindowTitle(paths.size() == 1 ? tr("Print %1").arg(QFileInfo(paths.first()).fileName()) : tr("Print pictures"));
    if (window) {
        dialog.winId();
        dialog.windowHandle()->setTransientParent(window);
        dialog.setWindowModality(Qt::WindowModal);
    }

    auto *choice = new QComboBox;
    choice->setObjectName(QStringLiteral("pictureSize"));
    const QLocale locale;
    for (const Size &size : sizes) {
        choice->addItem(size.way == Size::Fit          ? tr("Whole picture on the page")
                            : size.way == Size::Fill ? tr("Fill the page")
                                                     : tr("%1 × %2 cm").arg(locale.toString(size.width), locale.toString(size.length)));
    }
    // Between the pages and the colour, laid out as the dialog's own.
    if (auto *colour = dialog.findChild<QComboBox *>(QStringLiteral("colour"))) {
        QWidget *box = colour->parentWidget();
        if (auto *column = qobject_cast<QBoxLayout *>(box->parentWidget()->layout())) {
            auto *mine = new QWidget;
            auto *layout = new QVBoxLayout(mine);
            layout->setContentsMargins(box->layout()->contentsMargins());
            layout->setSpacing(box->layout()->spacing());
            auto *label = new QLabel(tr("Picture size"));
            if (const auto *theirs = box->findChild<QLabel *>()) {
                label->setFont(theirs->font());
                label->setPalette(theirs->palette());
                label->setStyleSheet(theirs->styleSheet());
            }
            label->setBuddy(choice);
            layout->addWidget(label);
            layout->addWidget(choice);
            column->insertWidget(column->indexOf(box), mine);
        }
    }

    // The preview draws every page again for each choice; keep them small.
    QHash<QString, QImage> small{{paths.first(), first}};
    QStringList unread;
    const auto paint = [&](QPrinter *target) {
        QPainter painter;
        if (!painter.begin(target)) {
            return false;
        }
        const bool preview = dialog.isPreview(target);
        const QPageRanges ranges = target->pageRanges();
        bool started = false;
        for (int i = 0; i < paths.size(); ++i) {
            if (!ranges.isEmpty() && !ranges.contains(i + 1)) {
                continue;
            }
            if (started) {
                target->newPage();
            }
            started = true;
            QImage image;
            if (preview) {
                if (!small.contains(paths.at(i))) {
                    small.insert(paths.at(i), ImageFile::read(paths.at(i), QSize(900, 900)));
                }
                image = small.value(paths.at(i));
            } else {
                image = ImageFile::read(paths.at(i));
                if (image.isNull()) {
                    unread.append(QFileInfo(paths.at(i)).fileName());
                }
            }
            if (!image.isNull()) {
                drawPage(painter, image, sizes.at(std::max(0, choice->currentIndex())), target->resolution());
            }
        }
        return painter.end();
    };
    QObject::connect(&dialog, &PrintDialog::paintRequested, &dialog, paint);
    if (auto *view = dialog.findChild<QPrintPreviewWidget *>()) {
        QObject::connect(choice, &QComboBox::currentIndexChanged, view, &QPrintPreviewWidget::updatePreview);
    }
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    if (!paint(&printer)) {
        QMessageBox::warning(nullptr, tr("Print"), tr("The printer couldn't be reached."));
    } else if (!unread.isEmpty()) {
        QMessageBox::warning(nullptr, tr("Print"), tr("%1 couldn't be read and came out blank.").arg(unread.join(QStringLiteral(", "))));
    }
}
