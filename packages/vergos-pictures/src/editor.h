#pragma once

#include <QImage>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickItem>
#include <QRectF>
#include <QThreadPool>
#include <QTransform>
#include <QVariantList>

// One thing drawn on a picture. Its points are places in the picture as the
// file holds it, so it stays on what it was drawn on when the picture is
// turned, flipped, straightened or cropped afterwards.
struct Mark {
    enum Kind { Pen, Arrow, Box, Text, Hide, RedEye };
    Kind kind = Pen;
    QList<QPointF> points;
    QColor colour;
    // Line width, letter height or eye size, in the picture's own pixels.
    qreal size = 0;
    QString text;
    bool operator==(const Mark &other) const = default;
};

// Everything done to a picture since it was opened.
struct Edit {
    int quarters = 0;
    bool flipped = false;
    qreal angle = 0;
    // Part of the straightened picture that is kept, 0 to 1 each way.
    QRectF crop{0, 0, 1, 1};
    int brightness = 0;
    int contrast = 0;
    int colour = 0;
    int warmth = 0;
    QList<Mark> marks;
    bool operator==(const Edit &other) const = default;
};

// Applies an Edit. The preview and the saved file both come from here, so
// what is saved is what was shown.
namespace Develop
{
// The size of the straightened picture before the crop, for a picture of
// `size`: the largest one of the same shape with no empty corners.
QSizeF frame(const QSizeF &size, const Edit &edit);
// From a place in the picture to its place in that frame.
QTransform toFrame(const QSizeF &size, const Edit &edit);
// `source` may be a smaller version of a picture `full` in size.
QImage run(const QImage &source, const QSize &full, const Edit &edit, bool cropped = true);
}

class PictureEditor : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString path READ path NOTIFY opened)
    Q_PROPERTY(bool ready READ ready NOTIFY opened)
    Q_PROPERTY(bool working READ working NOTIFY workingChanged)
    // Save is off for a kind it would lose something from.
    Q_PROPERTY(bool canSave READ canSave NOTIFY opened)
    Q_PROPERTY(bool modified READ modified NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(qreal angle READ angle WRITE setAngle NOTIFY changed)
    Q_PROPERTY(QRectF crop READ crop WRITE setCrop NOTIFY changed)
    Q_PROPERTY(int brightness READ brightness WRITE setBrightness NOTIFY changed)
    Q_PROPERTY(int contrast READ contrast WRITE setContrast NOTIFY changed)
    Q_PROPERTY(int colour READ colour WRITE setColour NOTIFY changed)
    Q_PROPERTY(int warmth READ warmth WRITE setWarmth NOTIFY changed)
    // Width over height of the straightened picture, and of the picture as
    // it was taken, for the shapes in Crop.
    Q_PROPERTY(qreal frameShape READ frameShape NOTIFY changed)
    // What will be saved, in pixels.
    Q_PROPERTY(QSize outputSize READ outputSize NOTIFY changed)
    // Shows the whole frame with the crop box over it.
    Q_PROPERTY(bool cropping MEMBER m_cropping WRITE setCropping NOTIFY changed)
    Q_PROPERTY(QSize room MEMBER m_room WRITE setRoom NOTIFY changed)

public:
    explicit PictureEditor(QObject *parent = nullptr);
    ~PictureEditor() override;

    QString path() const { return m_path; }
    bool ready() const { return !m_original.isNull(); }
    bool working() const { return m_working; }
    bool canSave() const { return m_canSave; }
    bool modified() const { return !(m_edit == Edit()); }
    bool canUndo() const { return !m_past.isEmpty(); }
    qreal angle() const { return m_edit.angle; }
    QRectF crop() const { return m_edit.crop; }
    int brightness() const { return m_edit.brightness; }
    int contrast() const { return m_edit.contrast; }
    int colour() const { return m_edit.colour; }
    int warmth() const { return m_edit.warmth; }
    qreal frameShape() const;
    QSize outputSize() const;
    const QImage &shown() const { return m_shown; }

    void setAngle(qreal angle);
    void setCrop(const QRectF &crop);
    void setBrightness(int value);
    void setContrast(int value);
    void setColour(int value);
    void setWarmth(int value);
    void setCropping(bool on);
    void setRoom(const QSize &room);

    Q_INVOKABLE void open(const QString &path);
    Q_INVOKABLE void close();
    // Marks the start of a change that Undo takes back in one go: one drag
    // of a slider, one stroke.
    Q_INVOKABLE void begin();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void resetLight();
    Q_INVOKABLE void rotate();
    Q_INVOKABLE void flip();
    // The largest crop of this shape (0 for any), in the middle.
    Q_INVOKABLE void cropTo(qreal shape);

    // Points are places in what is shown, 0 to 1 each way.
    Q_INVOKABLE void startMark(const QString &kind, const QColor &colour, const QPointF &at);
    Q_INVOKABLE void dragMark(const QPointF &to);
    Q_INVOKABLE void endMark();
    Q_INVOKABLE void addText(const QPointF &at, const QString &text, const QColor &colour);
    // The height of letters as a part of the height of what is shown.
    Q_INVOKABLE qreal textHeight() const;

    Q_INVOKABLE void save();
    Q_INVOKABLE void saveCopy();

Q_SIGNALS:
    void opened();
    void changed();
    void imageChanged();
    void workingChanged();
    void saved(const QString &path, bool copy);
    void failed(const QString &message);

private:
    void touch();
    void draw();
    QTransform shownToPicture() const;
    qreal visibleSide() const;
    void write(const QString &target, bool copy);

    QString m_path;
    qint64 m_stamp = 0;
    QImage m_original;
    // The original at the size needed on screen.
    QImage m_small;
    QImage m_shown;
    bool m_canSave = false;
    bool m_working = false;
    bool m_cropping = false;
    bool m_drawing = false;
    QPointF m_markStart;
    bool m_drawPending = false;
    QSize m_room{1200, 800};
    Edit m_edit;
    QList<Edit> m_past;
    int m_turn = 0;
    QThreadPool m_pool;
};

// Paints what the editor shows, fitted in the item.
class EditorView : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(PictureEditor *editor READ editor WRITE setEditor NOTIFY editorChanged)
    Q_PROPERTY(QRectF picture READ picture NOTIFY pictureChanged)

public:
    explicit EditorView(QQuickItem *parent = nullptr);
    PictureEditor *editor() const { return m_editor; }
    void setEditor(PictureEditor *editor);
    // Where the picture sits in the item.
    QRectF picture() const;

Q_SIGNALS:
    void editorChanged();
    void pictureChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *node, UpdatePaintNodeData *data) override;
    void geometryChange(const QRectF &now, const QRectF &before) override;

private:
    QPointer<PictureEditor> m_editor;
    bool m_fresh = false;
};
