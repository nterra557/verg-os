#include "editor.h"
#include "imagefile.h"
#include "library.h"

#include <QDir>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <QSGImageNode>

#include <algorithm>
#include <array>
#include <cmath>

namespace
{
bool lit(const Edit &edit)
{
    return edit.brightness != 0 || edit.contrast != 0 || edit.colour != 0 || edit.warmth != 0;
}

void applyLight(QImage &image, const Edit &edit)
{
    std::array<std::array<float, 256>, 3> curve;
    const double gamma = std::pow(2.0, -edit.brightness / 100.0);
    const double contrast = edit.contrast >= 0 ? 1 + edit.contrast / 100.0 : 1 + edit.contrast / 160.0;
    const double warm = edit.warmth / 100.0;
    const std::array<double, 3> gain{1 + 0.18 * warm, 1 + 0.02 * warm, 1 - 0.2 * warm};
    for (int channel = 0; channel < 3; ++channel) {
        for (int i = 0; i < 256; ++i) {
            double v = std::pow(i / 255.0, gamma) * gain[channel];
            v = 0.5 + (v - 0.5) * contrast;
            curve[channel][i] = float(std::clamp(v, 0.0, 1.0) * 255);
        }
    }
    const float colour = edit.colour >= 0 ? 1 + edit.colour / 80.0f : 1 + edit.colour / 100.0f;
    const bool see = image.hasAlphaChannel();
    if (see) {
        image.convertTo(QImage::Format_ARGB32);
    }
    for (int y = 0; y < image.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QRgb p = line[x];
            const float r = curve[0][qRed(p)];
            const float g = curve[1][qGreen(p)];
            const float b = curve[2][qBlue(p)];
            const float grey = 0.2126f * r + 0.7152f * g + 0.0722f * b;
            const auto part = [&](float v) { return int(std::clamp(grey + (v - grey) * colour, 0.0f, 255.0f) + 0.5f); };
            line[x] = qRgba(part(r), part(g), part(b), qAlpha(p));
        }
    }
    if (see) {
        image.convertTo(QImage::Format_ARGB32_Premultiplied);
    }
}

void clearRedEye(QImage &image, const QPointF &centre, qreal radius)
{
    const QRect area = QRectF(centre.x() - radius, centre.y() - radius, radius * 2, radius * 2).toAlignedRect().intersected(image.rect());
    for (int y = area.top(); y <= area.bottom(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = area.left(); x <= area.right(); ++x) {
            const double away = std::hypot(x + 0.5 - centre.x(), y + 0.5 - centre.y()) / radius;
            if (away >= 1) {
                continue;
            }
            const QRgb p = line[x];
            const double other = (qGreen(p) + qBlue(p)) / 2.0;
            const double red = qRed(p);
            // Only what glows red: skin and lids around it keep their colour.
            const double much = std::clamp((red - other * 1.35) / std::max(30.0, other * 0.5), 0.0, 1.0) * std::clamp((1 - away) * 5, 0.0, 1.0);
            if (much <= 0) {
                continue;
            }
            const int now = int(red + (std::min(other, red) * 0.85 - red) * much);
            line[x] = qRgba(now, qGreen(p), qBlue(p), qAlpha(p));
        }
    }
}

// Fills the shape with one flat colour, a little past its edges: nothing of
// the pixels that were there is left, not even mixed into the border.
void blackOut(QImage &image, const QPolygonF &shape)
{
    QPainterPath path;
    path.addPolygon(shape);
    path.closeSubpath();
    QPainterPathStroker edge;
    edge.setWidth(3);
    edge.setJoinStyle(Qt::MiterJoin);
    QPainter painter(&image);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.fillPath(path.united(edge.createStroke(path)), QColor(0x16, 0x18, 0x1d));
}

// The four corners of what was dragged across what is shown, as places in
// the picture: square to the window, however the picture is turned.
QList<QPointF> corners(const QPointF &a, const QPointF &b, const QTransform &toPicture)
{
    const QRectF rect = QRectF(a, b).normalized();
    return {toPicture.map(rect.topLeft()), toPicture.map(rect.topRight()), toPicture.map(rect.bottomRight()), toPicture.map(rect.bottomLeft())};
}
}

QSizeF Develop::frame(const QSizeF &size, const Edit &edit)
{
    const QSizeF turned = edit.quarters % 2 ? size.transposed() : size;
    if (edit.angle == 0 || turned.isEmpty()) {
        return turned;
    }
    const double a = std::abs(edit.angle) * M_PI / 180;
    const double grow = std::max(std::cos(a) + turned.height() / turned.width() * std::sin(a), std::cos(a) + turned.width() / turned.height() * std::sin(a));
    return turned / grow;
}

QTransform Develop::toFrame(const QSizeF &size, const Edit &edit)
{
    const QSizeF frame = Develop::frame(size, edit);
    QTransform map;
    map.translate(frame.width() / 2, frame.height() / 2);
    map.rotate(edit.angle);
    map.rotate(90 * edit.quarters);
    if (edit.flipped) {
        map.scale(-1, 1);
    }
    map.translate(-size.width() / 2, -size.height() / 2);
    return map;
}

QImage Develop::run(const QImage &source, const QSize &full, const Edit &edit, bool cropped)
{
    if (source.isNull() || full.isEmpty()) {
        return {};
    }
    const qreal k = qreal(source.width()) / full.width();
    const QSizeF size(source.size());
    const QSizeF whole = frame(size, edit);
    const QRectF part = cropped ? QRectF(edit.crop.x() * whole.width(), edit.crop.y() * whole.height(), edit.crop.width() * whole.width(), edit.crop.height() * whole.height())
                                : QRectF(QPointF(0, 0), whole);
    const QRect pixels(part.topLeft().toPoint(), QSize(std::max(1, qRound(part.width())), std::max(1, qRound(part.height()))));
    const QTransform place = toFrame(size, edit) * QTransform::fromTranslate(-pixels.x(), -pixels.y());

    QImage out;
    if (edit.angle == 0) {
        // Whole turns only move pixels; nothing is blurred.
        out = source;
        if (edit.flipped) {
            out = out.mirrored(true, false);
        }
        if (edit.quarters) {
            out = out.transformed(QTransform().rotate(90 * edit.quarters));
        }
        const QRect kept = pixels.intersected(out.rect());
        out = kept == out.rect() ? out.copy() : out.copy(kept);
    } else {
        out = QImage(pixels.size(), source.format());
        out.fill(source.hasAlphaChannel() ? Qt::transparent : Qt::black);
        QPainter painter(&out);
        painter.setRenderHints(QPainter::SmoothPixmapTransform | QPainter::Antialiasing);
        painter.setTransform(place);
        painter.drawImage(0, 0, source);
    }
    if (lit(edit)) {
        applyLight(out, edit);
    }

    // The marks' points are in the full picture's pixels.
    const QTransform map = QTransform::fromScale(k, k) * place;
    for (const Mark &mark : edit.marks) {
        if (mark.points.isEmpty()) {
            continue;
        }
        const qreal size = mark.size * k;
        if (mark.kind == Mark::RedEye) {
            clearRedEye(out, map.map(mark.points.first()), size);
            continue;
        }
        if (mark.kind == Mark::Hide) {
            if (mark.points.size() == 4) {
                blackOut(out, map.map(QPolygonF(mark.points)));
            }
            continue;
        }
        QPainter painter(&out);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(mark.colour, size, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        switch (mark.kind) {
        case Mark::Pen: {
            const QPolygonF line = map.map(QPolygonF(mark.points));
            if (line.size() == 1) {
                painter.drawPoint(line.first());
                break;
            }
            // Through the middles, so quick strokes come out round.
            QPainterPath path(line.first());
            for (qsizetype i = 1; i + 1 < line.size(); ++i) {
                path.quadTo(line.at(i), (line.at(i) + line.at(i + 1)) / 2);
            }
            path.lineTo(line.last());
            painter.drawPath(path);
            break;
        }
        case Mark::Arrow: {
            if (mark.points.size() < 2) {
                break;
            }
            const QPointF from = map.map(mark.points.first());
            const QPointF to = map.map(mark.points.last());
            const double way = std::atan2(to.y() - from.y(), to.x() - from.x());
            const double head = std::min(size * 5, std::hypot(to.x() - from.x(), to.y() - from.y()) * 0.6);
            QPainterPath path(from);
            path.lineTo(to);
            path.moveTo(to - QPointF(std::cos(way - 0.55), std::sin(way - 0.55)) * head);
            path.lineTo(to);
            path.lineTo(to - QPointF(std::cos(way + 0.55), std::sin(way + 0.55)) * head);
            painter.drawPath(path);
            break;
        }
        case Mark::Box:
            if (mark.points.size() == 4) {
                painter.drawPolygon(map.map(QPolygonF(mark.points)));
            }
            break;
        case Mark::Text: {
            QFont font = QGuiApplication::font();
            font.setPixelSize(std::max(1, qRound(size)));
            font.setWeight(QFont::DemiBold);
            painter.setFont(font);
            const QPointF at = map.map(mark.points.first());
            const QRectF room(at, QSizeF(1e6, 1e6));
            painter.drawText(room, Qt::AlignLeft | Qt::AlignTop | Qt::TextExpandTabs, mark.text);
            break;
        }
        default:
            break;
        }
    }
    return out;
}

PictureEditor::PictureEditor(QObject *parent)
    : QObject(parent)
{
    m_pool.setMaxThreadCount(1);
}

PictureEditor::~PictureEditor()
{
    // A save under way is finished, not dropped.
    m_pool.waitForDone();
}

void PictureEditor::open(const QString &path)
{
    close();
    m_path = path;
    m_stamp = QFileInfo(path).lastModified().toMSecsSinceEpoch();
    const int turn = ++m_turn;
    QPointer<PictureEditor> self(this);
    m_pool.start([self, turn, path] {
        QString error;
        const QImage image = ImageFile::read(path, {}, &error);
        const bool can = !image.isNull() && ImageFile::canOverwrite(path);
        QMetaObject::invokeMethod(qApp, [self, turn, image, can, error] {
            if (!self || turn != self->m_turn) {
                return;
            }
            if (image.isNull()) {
                Q_EMIT self->failed(error);
                return;
            }
            self->m_original = image;
            self->m_canSave = can;
            Q_EMIT self->opened();
            self->touch();
        }, Qt::QueuedConnection);
    });
}

void PictureEditor::close()
{
    ++m_turn;
    m_path.clear();
    m_original = {};
    m_small = {};
    m_shown = {};
    m_canSave = false;
    m_edit = {};
    m_past.clear();
    m_drawing = false;
    Q_EMIT opened();
    Q_EMIT changed();
    Q_EMIT imageChanged();
}

void PictureEditor::begin()
{
    if (m_past.isEmpty() || !(m_past.last() == m_edit)) {
        m_past.append(m_edit);
        Q_EMIT changed();
    }
}

void PictureEditor::undo()
{
    m_drawing = false;
    // A step that ended where it began is not one to take back.
    while (!m_past.isEmpty() && m_past.last() == m_edit) {
        m_past.removeLast();
    }
    if (!m_past.isEmpty()) {
        m_edit = m_past.takeLast();
    }
    touch();
}

void PictureEditor::touch()
{
    Q_EMIT changed();
    if (m_drawPending) {
        return;
    }
    // Several changes in one turn of the loop are drawn once.
    m_drawPending = true;
    QMetaObject::invokeMethod(this, [this] {
        m_drawPending = false;
        draw();
    }, Qt::QueuedConnection);
}

void PictureEditor::draw()
{
    if (m_original.isNull()) {
        return;
    }
    const QSizeF whole = Develop::frame(m_original.size(), m_edit);
    const QSizeF part = m_cropping ? whole : QSizeF(whole.width() * m_edit.crop.width(), whole.height() * m_edit.crop.height());
    const qreal needed = std::min(1.0, std::min(m_room.width() / part.width(), m_room.height() / part.height()));
    const int width = std::max(1, int(std::ceil(m_original.width() * needed)));
    // Straightening changes the scale a little with every step; the smaller
    // version is only made again when it is clearly too small or too large.
    if (m_small.isNull() || m_small.width() < width || m_small.width() > width * 1.5) {
        const int wanted = std::min(m_original.width(), int(width * 1.15));
        m_small = wanted == m_original.width() ? m_original : m_original.scaledToWidth(wanted, Qt::SmoothTransformation);
        const QImage::Format format = m_original.format();
        if (m_small.format() != format) {
            m_small.convertTo(format);
        }
    }
    m_shown = Develop::run(m_small, m_original.size(), m_edit, !m_cropping);
    Q_EMIT imageChanged();
}

qreal PictureEditor::frameShape() const
{
    const QSizeF whole = Develop::frame(m_original.size(), m_edit);
    return whole.isEmpty() ? 1 : whole.width() / whole.height();
}

QSize PictureEditor::outputSize() const
{
    const QSizeF whole = Develop::frame(m_original.size(), m_edit);
    return QSize(qRound(whole.width() * m_edit.crop.width()), qRound(whole.height() * m_edit.crop.height()));
}

void PictureEditor::setAngle(qreal angle)
{
    angle = std::clamp(angle, -15.0, 15.0);
    if (angle != m_edit.angle) {
        m_edit.angle = angle;
        touch();
    }
}

void PictureEditor::setCrop(const QRectF &crop)
{
    QRectF inside = crop.normalized().intersected(QRectF(0, 0, 1, 1));
    if (inside.width() < 0.01 || inside.height() < 0.01) {
        return;
    }
    if (inside != m_edit.crop) {
        m_edit.crop = inside;
        touch();
    }
}

void PictureEditor::setBrightness(int value)
{
    if (value != m_edit.brightness) {
        m_edit.brightness = std::clamp(value, -100, 100);
        touch();
    }
}

void PictureEditor::setContrast(int value)
{
    if (value != m_edit.contrast) {
        m_edit.contrast = std::clamp(value, -100, 100);
        touch();
    }
}

void PictureEditor::setColour(int value)
{
    if (value != m_edit.colour) {
        m_edit.colour = std::clamp(value, -100, 100);
        touch();
    }
}

void PictureEditor::setWarmth(int value)
{
    if (value != m_edit.warmth) {
        m_edit.warmth = std::clamp(value, -100, 100);
        touch();
    }
}

void PictureEditor::setCropping(bool on)
{
    if (on != m_cropping) {
        m_cropping = on;
        touch();
    }
}

void PictureEditor::setRoom(const QSize &room)
{
    if (room != m_room && !room.isEmpty()) {
        m_room = room;
        touch();
    }
}

void PictureEditor::resetLight()
{
    begin();
    m_edit.brightness = m_edit.contrast = m_edit.colour = m_edit.warmth = 0;
    touch();
}

void PictureEditor::rotate()
{
    begin();
    m_edit.quarters = (m_edit.quarters + 1) % 4;
    const QRectF c = m_edit.crop;
    m_edit.crop = QRectF(1 - c.y() - c.height(), c.x(), c.height(), c.width());
    touch();
}

void PictureEditor::flip()
{
    begin();
    // Left to right as it is seen now, whichever way up it is.
    m_edit.quarters = (4 - m_edit.quarters) % 4;
    m_edit.flipped = !m_edit.flipped;
    m_edit.angle = -m_edit.angle;
    const QRectF c = m_edit.crop;
    m_edit.crop = QRectF(1 - c.x() - c.width(), c.y(), c.width(), c.height());
    touch();
}

void PictureEditor::cropTo(qreal shape)
{
    begin();
    if (shape <= 0) {
        m_edit.crop = QRectF(0, 0, 1, 1);
    } else {
        const qreal relative = shape / frameShape();
        const qreal w = std::min(1.0, relative);
        const qreal h = std::min(1.0, 1 / relative);
        m_edit.crop = QRectF((1 - w) / 2, (1 - h) / 2, w, h);
    }
    touch();
}

QTransform PictureEditor::shownToPicture() const
{
    const QSizeF size(m_original.size());
    const QSizeF whole = Develop::frame(size, m_edit);
    const QRectF part = m_cropping ? QRectF(0, 0, 1, 1) : m_edit.crop;
    QTransform fromShown;
    fromShown.translate(part.x() * whole.width(), part.y() * whole.height());
    fromShown.scale(part.width() * whole.width(), part.height() * whole.height());
    return fromShown * Develop::toFrame(size, m_edit).inverted();
}

qreal PictureEditor::visibleSide() const
{
    const QSize size = outputSize();
    return std::max(size.width(), size.height());
}

void PictureEditor::startMark(const QString &kind, const QColor &colour, const QPointF &at)
{
    static const QHash<QString, Mark::Kind> kinds{
        {QStringLiteral("pen"), Mark::Pen},   {QStringLiteral("arrow"), Mark::Arrow}, {QStringLiteral("box"), Mark::Box},
        {QStringLiteral("hide"), Mark::Hide}, {QStringLiteral("eye"), Mark::RedEye},
    };
    if (m_original.isNull() || !kinds.contains(kind)) {
        return;
    }
    begin();
    Mark mark;
    mark.kind = kinds.value(kind);
    mark.colour = colour;
    mark.size = visibleSide() / (mark.kind == Mark::RedEye ? 45 : 200);
    mark.points.append(shownToPicture().map(at));
    m_edit.marks.append(mark);
    m_markStart = at;
    m_drawing = mark.kind != Mark::RedEye;
    touch();
}

void PictureEditor::dragMark(const QPointF &to)
{
    if (!m_drawing || m_edit.marks.isEmpty()) {
        return;
    }
    Mark &mark = m_edit.marks.last();
    const QPointF point = shownToPicture().map(to);
    if (mark.kind == Mark::Pen) {
        if (QLineF(mark.points.last(), point).length() < mark.size / 3) {
            return;
        }
        mark.points.append(point);
    } else if (mark.kind == Mark::Box || mark.kind == Mark::Hide) {
        mark.points = corners(m_markStart, to, shownToPicture());
    } else {
        mark.points = {mark.points.first(), point};
    }
    touch();
}

void PictureEditor::endMark()
{
    if (!m_drawing) {
        return;
    }
    m_drawing = false;
    const Mark &mark = m_edit.marks.last();
    // A click that never became an arrow or a box.
    const qreal reach = mark.points.size() == 4 ? QLineF(mark.points.at(0), mark.points.at(2)).length() : QLineF(mark.points.first(), mark.points.last()).length();
    if (mark.kind != Mark::Pen && reach < mark.size * 2) {
        m_edit.marks.removeLast();
        if (!m_past.isEmpty() && m_past.last() == m_edit) {
            m_past.removeLast();
        }
        touch();
    }
}

qreal PictureEditor::textHeight() const
{
    const QSize size = outputSize();
    return size.isEmpty() ? 0.05 : visibleSide() / 22 / size.height();
}

void PictureEditor::addText(const QPointF &at, const QString &text, const QColor &colour)
{
    if (m_original.isNull() || text.trimmed().isEmpty()) {
        return;
    }
    begin();
    Mark mark;
    mark.kind = Mark::Text;
    mark.colour = colour;
    mark.size = visibleSide() / 22;
    mark.text = text.trimmed();
    mark.points.append(shownToPicture().map(at));
    m_edit.marks.append(mark);
    touch();
}

void PictureEditor::save()
{
    if (!m_canSave || m_working) {
        return;
    }
    if (QFileInfo(m_path).lastModified().toMSecsSinceEpoch() != m_stamp) {
        Q_EMIT failed(tr("This picture has changed since you opened it. Use Save a copy to keep both."));
        return;
    }
    write(m_path, false);
}

void PictureEditor::saveCopy()
{
    if (m_original.isNull() || m_working) {
        return;
    }
    const QFileInfo info(m_path);
    const QString suffix = ImageFile::copySuffix(m_path);
    QString target;
    for (int i = 1;; ++i) {
        const QString name = i == 1 ? tr("%1 (edited)").arg(info.completeBaseName()) : tr("%1 (edited %2)").arg(info.completeBaseName()).arg(i);
        target = info.dir().filePath(name + QLatin1Char('.') + suffix);
        if (!QFileInfo::exists(target)) {
            break;
        }
    }
    write(target, true);
}

void PictureEditor::write(const QString &target, bool copy)
{
    m_working = true;
    Q_EMIT workingChanged();
    QPointer<PictureEditor> self(this);
    m_pool.start([self, target, copy, original = m_original, edit = m_edit, from = m_path] {
        QString error;
        const QImage image = Develop::run(original, original.size(), edit);
        const QByteArray contents = ImageFile::encode(image, target, from, &error);
        const bool good = !contents.isEmpty() && (copy ? ImageFile::create(target, contents, &error) : ImageFile::replace(target, contents, &error));
        QMetaObject::invokeMethod(qApp, [self, target, copy, good, error] {
            if (good) {
                Library::instance()->refresh({target});
            }
            if (!self) {
                return;
            }
            self->m_working = false;
            Q_EMIT self->workingChanged();
            if (good) {
                Q_EMIT self->saved(target, copy);
            } else {
                Q_EMIT self->failed(error);
            }
        }, Qt::QueuedConnection);
    });
}

EditorView::EditorView(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents);
}

void EditorView::setEditor(PictureEditor *editor)
{
    if (editor == m_editor) {
        return;
    }
    if (m_editor) {
        m_editor->disconnect(this);
    }
    m_editor = editor;
    if (editor) {
        connect(editor, &PictureEditor::imageChanged, this, [this] {
            m_fresh = true;
            Q_EMIT pictureChanged();
            update();
        });
    }
    m_fresh = true;
    Q_EMIT editorChanged();
    Q_EMIT pictureChanged();
    update();
}

QRectF EditorView::picture() const
{
    if (!m_editor || m_editor->shown().isNull() || width() <= 0 || height() <= 0) {
        return {};
    }
    const QSizeF size(m_editor->shown().size());
    const QSizeF fitted = size.scaled(QSizeF(width(), height()), Qt::KeepAspectRatio);
    return QRectF((width() - fitted.width()) / 2, (height() - fitted.height()) / 2, fitted.width(), fitted.height());
}

void EditorView::geometryChange(const QRectF &now, const QRectF &before)
{
    QQuickItem::geometryChange(now, before);
    if (now.size() != before.size()) {
        Q_EMIT pictureChanged();
        update();
    }
}

QSGNode *EditorView::updatePaintNode(QSGNode *node, UpdatePaintNodeData *)
{
    auto *image = static_cast<QSGImageNode *>(node);
    if (!m_editor || m_editor->shown().isNull()) {
        delete image;
        m_fresh = true;
        return nullptr;
    }
    if (!image) {
        image = window()->createImageNode();
        image->setOwnsTexture(true);
        image->setFiltering(QSGTexture::Linear);
        m_fresh = true;
    }
    if (m_fresh) {
        image->setTexture(window()->createTextureFromImage(m_editor->shown()));
        m_fresh = false;
    }
    image->setRect(picture());
    return image;
}
