#pragma once
#include <QQuickItem>
#include <QColor>
#include <QPointF>
#include <QRectF>
#include <QUuid>
#include <QVector>
#include <QUrl>
#include <QImage>
#include <QSet>
#include <QVariantList>
#include <QTimer>
#include <QElapsedTimer>
#include <QHash>
#include <array>
class QMimeData;

class Canvas : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QString tool READ tool WRITE setTool NOTIFY changed)
    Q_PROPERTY(double zoom READ zoom NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(bool selected READ hasSelection NOTIFY changed)
    Q_PROPERTY(int selectionCount READ selectionCount NOTIFY changed)
    Q_PROPERTY(QString selectedText READ selectedText NOTIFY changed)
    Q_PROPERTY(QString selectedKind READ selectedKind NOTIFY changed)
    Q_PROPERTY(QColor selectedColor READ selectedColor NOTIFY changed)
    Q_PROPERTY(bool selectedShape READ selectedShape NOTIFY changed)
    Q_PROPERTY(bool shapeTool READ shapeTool NOTIFY changed)
    Q_PROPERTY(bool connectorTool READ connectorTool NOTIFY changed)
    Q_PROPERTY(bool selectedConnector READ selectedConnector NOTIFY changed)
    Q_PROPERTY(QRectF selectionScreenRect READ selectionScreenRect NOTIFY changed)
    Q_PROPERTY(QColor shapeFill READ shapeFill NOTIFY changed)
    Q_PROPERTY(QColor shapeStroke READ shapeStroke NOTIFY changed)
    Q_PROPERTY(double shapeStrokeWidth READ shapeStrokeWidth NOTIFY changed)
    Q_PROPERTY(bool showWelcome READ showWelcome NOTIFY changed)
    Q_PROPERTY(bool pdfImporting READ pdfImporting NOTIFY changed)
    Q_PROPERTY(bool hasPdf READ hasPdf NOTIFY changed)
    Q_PROPERTY(double splitPosition READ splitPosition WRITE setSplitPosition NOTIFY changed)
    Q_PROPERTY(double pdfZoom READ pdfZoom NOTIFY changed)
    Q_PROPERTY(int pdfPageCount READ pdfPageCount NOTIFY changed)
    Q_PROPERTY(int pdfCurrentPage READ pdfCurrentPage NOTIFY changed)
    Q_PROPERTY(double pdfScrollSize READ pdfScrollSize NOTIFY changed)
    Q_PROPERTY(double pdfScrollPosition READ pdfScrollPosition WRITE setPdfScrollPosition NOTIFY changed)
    Q_PROPERTY(double editorZoom READ editorZoom NOTIFY changed)
    Q_PROPERTY(QColor objectInk READ objectInk WRITE setObjectInk NOTIFY changed)
    Q_PROPERTY(QVariantList markerColors READ markerColors NOTIFY changed)
    Q_PROPERTY(int activeMarkerSlot READ activeMarkerSlot NOTIFY changed)
    Q_PROPERTY(QColor markerColor READ markerColor NOTIFY changed)
    Q_PROPERTY(QColor rightPenColor READ rightPenColor WRITE setRightPenColor NOTIFY changed)
    Q_PROPERTY(double penWidth READ penWidth WRITE setPenWidth NOTIFY changed)
    Q_PROPERTY(bool dirty READ dirty NOTIFY changed)
    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY changed)
    Q_PROPERTY(QColor gridColor READ gridColor WRITE setGridColor NOTIFY changed)
    Q_PROPERTY(QColor selectionColor READ selectionColor WRITE setSelectionColor NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
public:
    explicit Canvas(QQuickItem *parent = nullptr);
    QString tool() const { return tool_; }
    double zoom() const { return zoom_; }
    int count() const { return objects_.size(); }
    bool selected() const { return selected_ >= 0; }
    bool hasSelection() const { return selectionCount() > 0 && !creating_; }
    int selectionCount() const { return selected() ? 1 : int(multiSelection_.size()); }
    QString selectedText() const;
    QString selectedKind() const;
    QColor selectedColor() const;
    bool selectedShape() const;
    bool shapeTool() const;
    bool connectorTool() const;
    bool selectedConnector() const;
    QRectF selectionScreenRect() const;
    QColor shapeFill() const;
    QColor shapeStroke() const;
    double shapeStrokeWidth() const;
    QColor objectInk() const;
    QVariantList markerColors() const;
    int activeMarkerSlot() const { return activeMarkerSlot_; }
    QColor markerColor() const { return markerColors_[activeMarkerSlot_]; }
    bool showWelcome() const { return !interacted_ && objects_.empty(); }
    bool dark() const { return dark_; }
    QColor gridColor() const { return gridColor_; }
    QColor selectionColor() const { return selectionColor_; }
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    QColor rightPenColor() const { return rightPenColor_; }
    double penWidth() const { return penWidth_; }
    bool dirty() const { return contentRevision_!=savedContentRevision_ || settingsRevision_!=savedSettingsRevision_; }
    void setRightPenColor(QColor value);
    void setPenWidth(double value);
    void setTool(QString value);
    void setObjectInk(QColor value);
    void setDark(bool value);
    void setGridColor(QColor value);
    void setSelectionColor(QColor value);
    Q_INVOKABLE void zoomBy(double factor);
    Q_INVOKABLE void home();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void removeSelection();
    Q_INVOKABLE void editText(QString value);
    Q_INVOKABLE void finishTextEdit(QString value, double height);
    Q_INVOKABLE void cancelTextEdit();
    Q_INVOKABLE void selectMarkerSlot(int index);
    Q_INVOKABLE void setMarkerSlotColor(int index, QColor value);
    Q_INVOKABLE void setShapeFill(QColor value);
    Q_INVOKABLE void setShapeStroke(QColor value);
    Q_INVOKABLE void setShapeStrokeWidth(double value);
    Q_INVOKABLE void lockSelection();
    Q_INVOKABLE void unlockObject(const QString &id);
    Q_INVOKABLE bool pasteImage();
    bool pasteImageData(const QMimeData &mime, QPointF canvasPosition);
    bool insertImage(const QImage &image, QPointF canvasPosition);
    bool pdfImporting() const { return pdfImporting_; }
    bool hasPdf() const { return pdfOpen_; }
    double splitPosition() const;
    void setSplitPosition(double value);
    double pdfZoom() const { return pdfZoom_; }
    int pdfPageCount() const;
    int pdfCurrentPage() const;
    double pdfScrollSize() const;
    double pdfScrollPosition() const;
    void setPdfScrollPosition(double value);
    Q_INVOKABLE void goToPdfPage(int page);
    double editorZoom() const;
    Q_INVOKABLE void closePdf();
    Q_INVOKABLE void zoomPdfBy(double factor);
    Q_INVOKABLE void importPdf(const QUrl &url);
    Q_INVOKABLE bool exportPdf(const QUrl &url);
    Q_INVOKABLE bool isLocalBoardFile(const QUrl &url) const;
    Q_INVOKABLE QString displayFileName(const QUrl &url) const { return url.fileName(); }
    Q_INVOKABLE bool save(const QUrl &url);
    Q_INVOKABLE bool load(const QUrl &url);
    Q_INVOKABLE void newBoard();
signals:
    void changed();
    void editRequested(QString text, double x, double y, double w, double h);
    void finishEditingRequested();
    void unlockRequested(QString id, double x, double y);
    void error(QString message);
    void pdfOpened(QString fileName);
protected:
    QSGNode *updatePaintNode(QSGNode *, UpdatePaintNodeData *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseUngrabEvent() override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void hoverMoveEvent(QHoverEvent *) override;
    void hoverLeaveEvent(QHoverEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void keyReleaseEvent(QKeyEvent *) override;
    void geometryChange(const QRectF &, const QRectF &) override;
private:
    struct Object {
        QUuid id = QUuid::createUuid();
        QString kind;
        QRectF rect;
        QColor color;
        QColor fillColor = Qt::transparent;
        QColor outlineColor = Qt::transparent;
        double outlineWidth = 2.0;
        QString text;
        QVector<QPointF> points;
        double strokeWidth = 3.2;
        QImage bitmap;
        QByteArray imagePng;
        QUuid from, to;
        int fromAnchor = -1, toAnchor = -1;
        bool locked = false;
        int pdfPage = 0;
        bool pdfLayer = false;
        uint revision = 0;
    };
    struct History {
        quint64 beforeRevision, afterRevision;
        QVector<Object> before, after;
    };
    struct Anchor {
        QUuid id;
        int index = -1;
        QPointF point;
        bool precise = false;
        bool attached() const { return !id.isNull(); }
    };
    QVector<Object> objects_;
    QVector<History> undo_, redo_;
    QVector<Object> before_;
    quint64 editSerial_=0, contentRevision_=0, savedContentRevision_=0;
    quint64 settingsRevision_=0, savedSettingsRevision_=0;
    void markSaved();
    QString tool_ = "select";
    QColor ink_ = QColor("#F8DD82");
    QColor textInk_;
    QColor shapeInk_;
    QColor connectorInk_;
    QColor gridColor_ = QColor("#CAC4D0");
    QColor selectionColor_ = QColor("#6750A4");
    std::array<QColor,3> markerColors_{QColor("#6750A4"),QColor("#E56B6F"),QColor("#269A83")};
    int activeMarkerSlot_ = 0;
    QColor rightPenColor_{"#B13E54"};
    double penWidth_ = 5;
    Qt::MouseButton penButton_ = Qt::NoButton;
    QSet<QUuid> multiSelection_;
    QUuid editingId_;
    QUuid freshTextId_;
    bool interacted_ = false;
    bool pdfImporting_ = false;
    bool pdfOpen_ = false, activePdf_ = false, pdfFitWidth_ = true;
    double splitRatio_ = 0.5, pdfZoom_ = 1.0;
    QPointF pdfOffset_;
    QString pdfName_;
    QByteArray pdfSource_;
    QHash<int,QImage> pdfHighRes_;
    QHash<int,int> pdfFailedResolution_;
    QSet<int> pdfRepairPages_;
    QTimer pdfRenderTimer_;
    bool pdfRendering_=false;
    uint pdfGeneration_=0;
    QPointF offset_;
    double zoom_ = 1.0;
    int selected_ = -1;
    bool pendingConnector_ = false, connectorHovered_ = false;
    Anchor pendingStart_, snapPreview_;
    QPointF hoverWorld_;
    int endpointDrag_ = -1;
    bool dark_ = false, space_ = false, moving_ = false, panning_ = false, creating_ = false;
    bool gestureChanged_ = false;
    bool erasing_ = false, lassoing_ = false;
    QVector<QPointF> lassoPoints_;
    int resizeCorner_ = -1;
    QPointF resizeAnchor_;
    QSizeF resizeOriginalSize_;
    struct LaserStroke { QVector<QPointF> points; qint64 fadeStart=-1; };
    QVector<LaserStroke> laserStrokes_;
    Qt::MouseButton laserButton_=Qt::NoButton;
    QElapsedTimer laserClock_;
    QTimer laserTimer_;
    void finishLaserStroke();
    uint sceneEpoch_ = 0;
    QPointF last_, origin_;
    bool pdfAt(QPointF point) const { return pdfOpen_ && point.x()<splitPosition(); }
    double paneZoom(bool pdf) const { return pdf?pdfZoom_:zoom_; }
    double activeZoom() const { return paneZoom(activePdf_); }
    QPointF paneOffset(bool pdf) const;
    QPointF worldIn(QPointF p, bool pdf) const { return (p-paneOffset(pdf))/paneZoom(pdf); }
    QPointF screenIn(QPointF p, bool pdf) const { return paneOffset(pdf)+p*paneZoom(pdf); }
    QPointF world(QPointF p) const { return worldIn(p,activePdf_); }
    QPointF screen(QPointF p) const { return screenIn(p,activePdf_); }
    bool selectionPdf() const;
    QRectF pdfDocumentBounds() const;
    double pdfScrollExtent() const;
    void clampPdfOffset();
    void fitPdf();
    void detachForeignLinks();
    void requestPdfRender();
    void resetPdfRender();
    int hit(QPointF p, bool lockedOnly=false) const;
    QRectF bounds(const Object &) const;
    QRectF selectionBounds() const;
    void clearSelection();
    void eraseAlong(QPointF from, QPointF to);
    void finishLasso();
    void restoreToolCursor();
    bool appendImage(const QImage &image, QPointF canvasPosition);
    bool isSelected(const Object &object) const;
    QPointF anchorPoint(const Object &object, int index) const;
    QPointF endpoint(QUuid id, int anchor, QPointF fallback) const;
    QPointF connectorPoint(const Object &object, int end) const;
    Anchor findAnchor(QPointF point, bool allowInside=false) const;
    Anchor orientAnchor(const Anchor &anchor, QPointF toward) const;
    void assignEndpoint(Object &object, int end, const Anchor &anchor);
    void resetConnectorPreview();
    void checkpoint();
    void commit();
    void refresh();
    void zoomAt(QPointF position, double factor);
    void editSelected();
    void finishEditing();
};
