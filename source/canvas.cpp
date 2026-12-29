#include "canvas.h"
#include "pdfimport.h"
#include <QPdfWriter>
#include <QThread>
#include <QFileInfo>
#include <QDebug>
#include <memory>
#include <QSGGeometryNode>
#include <QSGClipNode>
#include <QSGFlatColorMaterial>
#include <QSGSimpleTextureNode>
#include <QSGSimpleRectNode>
#include <QSGTransformNode>
#include <QQuickWindow>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPolygonF>
#include <QGuiApplication>
#include <QClipboard>
#include <QMimeData>
#include <QPixmap>
#include <QImageReader>
#include <QBuffer>
#include <QMouseEvent>
#include <QHoverEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QSaveFile>
#include <QFile>
#include <QLineF>
#include <QHash>
#include <QSet>
#include <QCursor>
#include <QKeySequence>
#include <QStringList>
#include <algorithm>
#include <cmath>
#include <limits>

namespace {
using Points = QVector<QPointF>;

const QCursor &markerCursor() {
    static const QCursor cursor=[] {
        // Та же геометрия, что на кнопке. Острие SVG находится в (12, 3).
        QImageReader reader(":/icons/pen_nib.svg");
        reader.setScaledSize(QSize(24,24));
        const QImage nib=reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        if(nib.isNull()) return QCursor(Qt::CrossCursor);
        const QPoint hotspot(12,3);
        QImage halo=nib;
        {
            QPainter painter(&halo);
            painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
            painter.fillRect(halo.rect(),Qt::white);
        }
        QPixmap pixmap(nib.size());
        pixmap.fill(Qt::transparent);
        {
            QPainter painter(&pixmap);
            for(const QPoint offset : {QPoint(-1,0),QPoint(1,0),QPoint(0,-1),QPoint(0,1)})
                painter.drawImage(offset,halo);
            painter.drawImage(QPoint(),nib);
        }
        return QCursor(pixmap,hotspot.x(),hotspot.y());
    }();
    return cursor;
}
bool isShapeKind(const QString &kind) {
    return kind=="rect" || kind=="square" || kind=="ellipse" ||
           kind=="parallelogram" || kind=="trapezoid" || kind=="rhombus";
}
bool isConnectorKind(const QString &kind) { return kind=="arrow" || kind=="line"; }
bool isAnchorTarget(const QString &kind) { return isShapeKind(kind)||kind=="note"||kind=="text"||kind=="image"; }
QPolygonF shapePolygon(const QString &kind, QRectF r) {
    r=r.normalized();
    const auto center=r.center();
    const double inset=r.width()*0.22;
    if(kind=="ellipse") {
        QPolygonF vertices;
        constexpr int segments=96;
        vertices.reserve(segments);
        for(int i=0;i<segments;++i) {
            double a=i*6.28318530718/segments;
            vertices.append(center+QPointF(std::cos(a)*r.width()/2,std::sin(a)*r.height()/2));
        }
        return vertices;
    }
    if(kind=="parallelogram")
        return QPolygonF({r.topLeft()+QPointF(inset,0),r.topRight(),r.bottomRight()-QPointF(inset,0),r.bottomLeft()});
    if(kind=="trapezoid")
        return QPolygonF({r.topLeft()+QPointF(inset,0),r.topRight()-QPointF(inset,0),r.bottomRight(),r.bottomLeft()});
    if(kind=="rhombus")
        return QPolygonF({QPointF(center.x(),r.top()),QPointF(r.right(),center.y()),QPointF(center.x(),r.bottom()),QPointF(r.left(),center.y())});
    return QPolygonF({r.topLeft(),r.topRight(),r.bottomRight(),r.bottomLeft()});
}
QRectF squareFrom(QPointF anchor, QPointF corner, double minimum=0) {
    QPointF delta=corner-anchor;
    double side=std::max({std::abs(delta.x()),std::abs(delta.y()),minimum});
    return QRectF(anchor,anchor+QPointF(delta.x()<0?-side:side,delta.y()<0?-side:side)).normalized();
}
void triangle(Points &p, QPointF a, QPointF b, QPointF c) { p << a << b << c; }
void quad(Points &p, QPointF a, QPointF b, QPointF c, QPointF d) {
    triangle(p, a, b, c); triangle(p, a, c, d);
}
void line(Points &p, QPointF a, QPointF b, double width) {
    QPointF d = b - a;
    double length = std::hypot(d.x(), d.y());
    if (length < 0.00001) return;
    QPointF n = QPointF(-d.y(), d.x()) * (width / (2 * length));
    quad(p, a+n, b+n, b-n, a-n);
}
void disc(Points &p, QPointF center, double radius) {
    constexpr int segments=12;
    for(int i=0;i<segments;++i) {
        double a=i*6.28318530718/segments, b=(i+1)*6.28318530718/segments;
        triangle(p,center,center+QPointF(std::cos(a),std::sin(a))*radius,
                 center+QPointF(std::cos(b),std::sin(b))*radius);
    }
}
QSGGeometryNode *mesh(const Points &points, QColor color) {
    auto node = new QSGGeometryNode;
    auto g = new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), points.size());
    g->setDrawingMode(QSGGeometry::DrawTriangles);
    auto v = g->vertexDataAsPoint2D();
    for (int i=0; i<points.size(); ++i) v[i].set(float(points[i].x()), float(points[i].y()));
    auto material = new QSGFlatColorMaterial;
    material->setColor(color);
    node->setGeometry(g); node->setMaterial(material);
    node->setFlag(QSGNode::OwnsGeometry); node->setFlag(QSGNode::OwnsMaterial);
    return node;
}
void clearChildren(QSGNode *node) {
    while (auto child = node->firstChild()) { node->removeChildNode(child); delete child; }
}
struct RenderObject : QSGNode {
    uint revision = 0;
    bool ready = false;
    QSGSimpleTextureNode *imageNode = nullptr;
    qint64 imageKey=0;
};
struct RenderPane : QSGNode {
    QSGNode *grid = new QSGNode;
    QSGTransformNode *world = new QSGTransformNode;
    QSGNode *selection = new QSGNode;
    QHash<QUuid, RenderObject*> cache;
    QVector<QUuid> order;
    uint epoch = 0;
    RenderPane() { appendChildNode(grid); appendChildNode(world); appendChildNode(selection); }
};
struct RenderRoot : QSGNode {
    QSGNode *laser=new QSGNode;
    QSGClipNode *leftClip=new QSGClipNode, *rightClip=new QSGClipNode;
    RenderPane *left=new RenderPane, *right=new RenderPane;
    RenderRoot() {
        leftClip->setIsRectangular(true);rightClip->setIsRectangular(true);
        leftClip->appendChildNode(left);rightClip->appendChildNode(right);
        appendChildNode(leftClip);appendChildNode(rightClip);appendChildNode(laser);
    }
};
double distanceToSegment(QPointF p, QPointF a, QPointF b) {
    QPointF d = b-a;
    double length2 = QPointF::dotProduct(d,d);
    double t = length2 > 0 ? std::clamp(QPointF::dotProduct(p-a,d)/length2,0.0,1.0) : 0;
    QPointF e = p-(a+d*t);
    return std::hypot(e.x(),e.y());
}
double segmentDistance(QPointF a, QPointF b, QPointF c, QPointF d) {
    if(QLineF(a,b).intersects(QLineF(c,d))==QLineF::BoundedIntersection) return 0;
    return std::min({distanceToSegment(a,c,d),distanceToSegment(b,c,d),
                     distanceToSegment(c,a,b),distanceToSegment(d,a,b)});
}
constexpr qint64 laserFadeMs=850;
constexpr qint64 maxDocumentBytes=256LL*1024*1024;
constexpr int maxImageDimension=4096;
QJsonArray pointJson(QPointF p) { return {p.x(), p.y()}; }
QPointF readPoint(const QJsonValue &v) {
    auto a = v.toArray();
    if (a.size() < 2) return {};
    return {a.at(0).toDouble(), a.at(1).toDouble()};
}
}

Canvas::Canvas(QQuickItem *parent) : QQuickItem(parent) {
    setFlag(ItemHasContents, true);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::MiddleButton | Qt::RightButton);
    setAcceptHoverEvents(true);
    setFocus(true);
    setClip(true);
    pdfRenderTimer_.setSingleShot(true);pdfRenderTimer_.setInterval(160);
    connect(&pdfRenderTimer_,&QTimer::timeout,this,&Canvas::requestPdfRender);
    laserClock_.start();
    laserTimer_.setInterval(16);
    connect(&laserTimer_,&QTimer::timeout,this,[this] {
        const auto now=laserClock_.elapsed();
        laserStrokes_.removeIf([now](const LaserStroke &stroke){return stroke.fadeStart>=0 && now-stroke.fadeStart>=laserFadeMs;});
        if(std::none_of(laserStrokes_.cbegin(),laserStrokes_.cend(),[](const LaserStroke &stroke){return stroke.fadeStart>=0;})) laserTimer_.stop();
        update();
    });
}
void Canvas::refresh() { if(pdfOpen_&&!pdfSource_.isEmpty()) pdfRenderTimer_.start();update();emit changed(); }
QString Canvas::selectedText() const { return selected() ? objects_[selected_].text : QString(); }
QString Canvas::selectedKind() const { return selected() ? objects_[selected_].kind : multiSelection_.empty()?QString():QStringLiteral("multiple"); }
QColor Canvas::selectedColor() const { return selectedShape()?shapeStroke():selected()?objects_[selected_].color:objectInk(); }
bool Canvas::selectedShape() const { return selected() && !creating_ && !objects_[selected_].locked && isShapeKind(objects_[selected_].kind); }
bool Canvas::shapeTool() const { return isShapeKind(tool_); }
bool Canvas::connectorTool() const { return isConnectorKind(tool_); }
bool Canvas::selectedConnector() const { return selected() && !creating_ && !objects_[selected_].locked && isConnectorKind(objects_[selected_].kind); }
QRectF Canvas::selectionScreenRect() const {
    if(!hasSelection()) return {};
    QRectF r=selectionBounds();
    return QRectF(screenIn(r.topLeft(),selectionPdf()),screenIn(r.bottomRight(),selectionPdf())).normalized();
}
QColor Canvas::shapeFill() const { return selectedShape()?objects_[selected_].fillColor:QColor(Qt::transparent); }
QColor Canvas::shapeStroke() const {
    if(selectedShape()) return objects_[selected_].outlineColor;
    return shapeInk_.isValid()?shapeInk_:QColor(dark_?"#E6E0E9":"#1D1B20");
}
double Canvas::shapeStrokeWidth() const { return selectedShape()?objects_[selected_].outlineWidth:2.0; }
void Canvas::setShapeFill(QColor value) {
    if(!selectedShape() || !value.isValid() || shapeFill()==value) return;
    checkpoint();objects_[selected_].fillColor=value;++objects_[selected_].revision;commit();refresh();
}
void Canvas::setShapeStroke(QColor value) {
    if(!selectedShape() || !value.isValid() || shapeStroke()==value) return;
    checkpoint();objects_[selected_].outlineColor=value;++objects_[selected_].revision;commit();refresh();
}
void Canvas::setShapeStrokeWidth(double value) {
    if(!selectedShape() || !std::isfinite(value)) return;
    value=std::clamp(value,0.5,16.0);
    if(shapeStrokeWidth()==value) return;
    checkpoint();objects_[selected_].outlineWidth=value;++objects_[selected_].revision;commit();refresh();
}
void Canvas::lockSelection() {
    finishEditing();
    if(!hasSelection()) return;
    checkpoint();
    for(auto &object:objects_) if(isSelected(object)) {object.locked=true;++object.revision;}
    clearSelection();resetConnectorPreview();commit();refresh();
}
void Canvas::unlockObject(const QString &id) {
    finishEditing();
    const QUuid uuid(id);
    for(int index=0;index<objects_.size();++index) {
        if(objects_[index].id!=uuid || !objects_[index].locked || objects_[index].pdfPage) continue;
        checkpoint();
        objects_[index].locked=false;
        ++objects_[index].revision;
        clearSelection();selected_=index;activePdf_=objects_[index].pdfLayer;tool_="select";
        resetConnectorPreview();restoreToolCursor();commit();refresh();forceActiveFocus();
        return;
    }
}
QColor Canvas::objectInk() const {
    if(selectedShape() || shapeTool()) return shapeStroke();
    if (selected() && !creating_) return objects_[selected_].color;
    if (connectorTool()) return connectorInk_.isValid()?connectorInk_:QColor(dark_?"#CAC4D0":"#64748B");
    if (tool_ == "text") return textInk_.isValid() ? textInk_ : QColor(dark_ ? "#E6E0E9" : "#1D1B20");
    return ink_;
}
QVariantList Canvas::markerColors() const {
    QVariantList result;
    for (const auto &color:markerColors_) result.append(color);
    return result;
}
void Canvas::selectMarkerSlot(int index) {
    if (index<0 || index>=int(markerColors_.size())) return;
    if(activeMarkerSlot_!=index) ++settingsRevision_;
    activeMarkerSlot_=index;
    setTool("pen");
    refresh();
}
void Canvas::setMarkerSlotColor(int index, QColor value) {
    if(index<0 || index>=int(markerColors_.size()) || !value.isValid()) return;
    if(markerColors_[index]!=value || activeMarkerSlot_!=index) ++settingsRevision_;
    markerColors_[index]=value;
    activeMarkerSlot_=index;
    refresh();
}
void Canvas::setRightPenColor(QColor value) {
    if(value.isValid() && rightPenColor_!=value) { rightPenColor_=value; ++settingsRevision_; refresh(); }
}
void Canvas::setPenWidth(double value) {
    if(!std::isfinite(value)) return;
    value=std::clamp(value,1.0,32.0);
    if(penWidth_!=value) { penWidth_=value;++settingsRevision_;refresh(); }
}
void Canvas::clearSelection() { selected_=-1; multiSelection_.clear(); }
bool Canvas::isSelected(const Object &object) const {
    return (selected() && objects_[selected_].id==object.id) || multiSelection_.contains(object.id);
}
QRectF Canvas::selectionBounds() const {
    if(selected()) return isShapeKind(objects_[selected_].kind)?objects_[selected_].rect.normalized():bounds(objects_[selected_]);
    QRectF result;
    for(const auto &object:objects_) if(multiSelection_.contains(object.id)) result=result.united(bounds(object));
    return result;
}
void Canvas::restoreToolCursor() {
    if(tool_=="pen") setCursor(markerCursor());
    else if(tool_=="eraser" || tool_=="lasso" || shapeTool() || connectorTool())
        setCursor(Qt::CrossCursor);
    else if(tool_=="hand") setCursor(Qt::OpenHandCursor);
    else unsetCursor();
}
void Canvas::finishEditing() {
    if (!editingId_.isNull()) emit finishEditingRequested();
}
void Canvas::setTool(QString value) {
    if(value=="note") return;
    if (tool_ == value && editingId_.isNull()) return;
    if(penButton_!=Qt::NoButton) mouseUngrabEvent();
    finishEditing();
    if (value != "select") clearSelection();
    tool_ = value; resetConnectorPreview(); restoreToolCursor(); refresh(); forceActiveFocus();
}
void Canvas::setDark(bool value) { if (dark_ != value) { dark_ = value; refresh(); } }
void Canvas::setGridColor(QColor value) { if (value.isValid() && gridColor_ != value) { gridColor_ = value; refresh(); } }
void Canvas::setSelectionColor(QColor value) { if (value.isValid() && selectionColor_ != value) { selectionColor_ = value; refresh(); } }
void Canvas::setObjectInk(QColor value) {
    if (!value.isValid()) return;
    if(selectedShape()) {setShapeStroke(value);return;}
    if(shapeTool()) {shapeInk_=value;refresh();return;}
    // Цвета маркера живут в своих слотах. Палитра объектов сюда не лезет.
    if (connectorTool() || selectedConnector()) connectorInk_=value;
    else if (tool_ == "text" || selectedKind() == "text") textInk_ = value;
    else ink_ = value;
    if (!multiSelection_.empty()) {
        bool changed=false;
        for(const auto &o:objects_) if(!o.locked && multiSelection_.contains(o.id) && o.kind!="image" && (isShapeKind(o.kind)?o.outlineColor:o.color)!=value) {changed=true;break;}
        if(changed) {
            checkpoint();
            for(auto &o:objects_) if(!o.locked && multiSelection_.contains(o.id) && o.kind!="image") {
                if(isShapeKind(o.kind)) o.outlineColor=value;
                else o.color=value;
                ++o.revision;
            }
            commit();
        }
    } else if (selected() && !objects_[selected_].locked && objects_[selected_].kind!="image" && objects_[selected_].color != value) {
        bool fresh = objects_[selected_].id == freshTextId_;
        if (!fresh) checkpoint();
        objects_[selected_].color = value;
        ++objects_[selected_].revision;
        if (!fresh) commit();
    }
    refresh();
}
void Canvas::checkpoint() { before_ = objects_; }
void Canvas::markSaved() { savedContentRevision_=contentRevision_; savedSettingsRevision_=settingsRevision_; }
void Canvas::commit() {
    const auto previous=contentRevision_;
    contentRevision_=++editSerial_;
    undo_.append({previous,contentRevision_,before_,objects_});
    if (undo_.size() > 60) undo_.removeFirst();
    redo_.clear();
    before_.clear();
}
void Canvas::undo() {
    finishEditing();
    if (undo_.empty()) return;
    auto entry = undo_.takeLast(); objects_ = entry.before; contentRevision_=entry.beforeRevision; redo_.append(entry);
    clearSelection(); resetConnectorPreview(); ++sceneEpoch_; refresh();
}
void Canvas::redo() {
    finishEditing();
    if (redo_.empty()) return;
    auto entry = redo_.takeLast(); objects_ = entry.after; contentRevision_=entry.afterRevision; undo_.append(entry);
    clearSelection(); resetConnectorPreview(); ++sceneEpoch_; refresh();
}
void Canvas::removeSelection() {
    finishEditing();
    if (!hasSelection()) return;
    checkpoint();
    auto ids=multiSelection_;
    if(selected()) ids.insert(objects_[selected_].id);
    // Keep locked connectors in place even when their former anchor is deleted.
    for(auto &o:objects_) if(o.locked && isConnectorKind(o.kind) && o.points.size()>=2) {
        if(ids.contains(o.from)) {o.points.first()=connectorPoint(o,0);o.from={};o.fromAnchor=-1;++o.revision;}
        if(ids.contains(o.to)) {o.points.last()=connectorPoint(o,1);o.to={};o.toAnchor=-1;++o.revision;}
    }
    objects_.erase(std::remove_if(objects_.begin(),objects_.end(),[&](const Object &o){return !o.locked&&(ids.contains(o.id)||ids.contains(o.from)||ids.contains(o.to));}),objects_.end());
    clearSelection(); resetConnectorPreview(); commit(); refresh();
}
void Canvas::editText(QString value) {
    finishTextEdit(value, 0);
}
void Canvas::finishTextEdit(QString value, double height) {
    if (!selected()) { editingId_ = {}; return; }
    auto &o = objects_[selected_];
    if (o.kind != "note" && o.kind != "text") return;
    bool fresh = o.id == freshTextId_;
    if (fresh && value.isEmpty()) { cancelTextEdit(); return; }
    double newHeight = o.kind == "text" ? std::max(o.rect.height(), std::min(height, 100000.0)) : o.rect.height();
    bool changed = fresh || o.text != value || o.rect.height() != newHeight;
    if (changed) {
        if (!fresh) checkpoint();
        objects_[selected_].text = value;
        objects_[selected_].rect.setHeight(newHeight);
        ++objects_[selected_].revision;
        commit();
    }
    editingId_ = {};
    freshTextId_ = {};
    ++objects_[selected_].revision;
    refresh();
}
void Canvas::cancelTextEdit() {
    editingId_ = {};
    if (selected() && objects_[selected_].id == freshTextId_) {
        objects_.removeAt(selected_);
        selected_ = -1;
        before_.clear();
    }
    freshTextId_ = {};
    if (selected()) ++objects_[selected_].revision;
    refresh();
}
void Canvas::editSelected() {
    if (!selected() || objects_[selected_].locked) return;
    auto &o = objects_[selected_];
    if (o.kind != "note" && o.kind != "text") return;
    editingId_ = o.id;
    ++o.revision;
    refresh();
    activePdf_=o.pdfLayer && pdfOpen_;
    QPointF p = screen(o.rect.topLeft());
    emit editRequested(o.text,p.x(),p.y(),o.rect.width()*activeZoom(),o.rect.height()*activeZoom());
}
double Canvas::splitPosition() const {
    return std::clamp(width()*splitRatio_,std::min(250.0,width()*0.32),std::max(width()-250.0,width()*0.68));
}
QPointF Canvas::paneOffset(bool pdf) const {
    return pdf?pdfOffset_:offset_+QPointF(pdfOpen_?splitPosition():0,0);
}
bool Canvas::selectionPdf() const {
    if(!pdfOpen_) return false;
    if(selected()) return objects_[selected_].pdfLayer;
    for(const auto &o:objects_) if(multiSelection_.contains(o.id)) return o.pdfLayer;
    return activePdf_;
}
double Canvas::editorZoom() const { return paneZoom(selectionPdf()); }
QRectF Canvas::pdfDocumentBounds() const {
    QRectF document;
    for(const auto &o:objects_) if(o.pdfPage) document=document.united(o.rect);
    return document;
}
double Canvas::pdfScrollExtent() const {
    return std::max(height(),pdfDocumentBounds().bottom()*pdfZoom_+48);
}
int Canvas::pdfPageCount() const {
    int count=0;
    for(const auto &o:objects_) if(o.pdfPage>0) ++count;
    return count;
}
int Canvas::pdfCurrentPage() const {
    if(!pdfOpen_) return 0;
    const double extent=pdfScrollExtent();
    const double scrolled=24-pdfOffset_.y();
    const int count=pdfPageCount();
    if(extent>height()+1 && scrolled>=extent-height()-1) return count;
    const double top=scrolled/pdfZoom_;
    for(const auto &o:objects_) if(o.pdfPage && o.rect.bottom()>top) return o.pdfPage;
    return count;
}
double Canvas::pdfScrollSize() const {
    return pdfOpen_&&pdfScrollExtent()>0?std::clamp(height()/pdfScrollExtent(),0.0,1.0):1.0;
}
double Canvas::pdfScrollPosition() const {
    return pdfOpen_&&pdfScrollExtent()>0?std::clamp((24-pdfOffset_.y())/pdfScrollExtent(),0.0,1.0-pdfScrollSize()):0.0;
}
void Canvas::setPdfScrollPosition(double value) {
    if(!pdfOpen_||!std::isfinite(value)) return;
    const double y=24-std::clamp(value,0.0,1.0-pdfScrollSize())*pdfScrollExtent();
    if(std::abs(y-pdfOffset_.y())<0.25) return;
    finishEditing();pdfOffset_.setY(y);clampPdfOffset();refresh();
}
void Canvas::goToPdfPage(int page) {
    if(!pdfOpen_) return;
    page=std::clamp(page,1,pdfPageCount());
    for(const auto &o:objects_) if(o.pdfPage==page) {
        finishEditing();pdfOffset_.setY(24-o.rect.top()*pdfZoom_);clampPdfOffset();refresh();forceActiveFocus();return;
    }
}
void Canvas::clampPdfOffset() {
    if(!pdfOpen_) return;
    const QRectF document=pdfDocumentBounds();
    if(document.isEmpty()) return;
    const double minY=std::min(24.0,height()-document.bottom()*pdfZoom_-24);
    pdfOffset_.setY(std::clamp(pdfOffset_.y(),minY,24.0));
    const double visibleWidth=splitPosition();
    if(document.width()*pdfZoom_+100<=visibleWidth) pdfOffset_.setX((visibleWidth+72-document.width()*pdfZoom_)/2-document.left()*pdfZoom_);
    else pdfOffset_.setX(std::clamp(pdfOffset_.x(),visibleWidth-16-document.right()*pdfZoom_,84-document.left()*pdfZoom_));
}
void Canvas::setSplitPosition(double value) {
    if(!pdfOpen_||width()<=0||!std::isfinite(value)) return;
    finishEditing();
    const double old=splitPosition();
    splitRatio_=std::clamp(value/width(),0.25,0.75);
    if(pdfFitWidth_) {
        const double scroll=pdfOffset_.y()/pdfZoom_;
        fitPdf();pdfOffset_.setY(scroll*pdfZoom_);
    } else pdfOffset_.rx()+=(splitPosition()-old)/2;
    clampPdfOffset();refresh();
}
void Canvas::fitPdf() {
    QRectF document;
    for(const auto &o:objects_) if(o.pdfPage) document=document.united(o.rect);
    if(document.isEmpty()) return;
    pdfFitWidth_=true;
    pdfZoom_=std::clamp((splitPosition()-112)/document.width(),0.05,1.5);
    pdfOffset_=QPointF((splitPosition()+72-document.width()*pdfZoom_)/2-document.left()*pdfZoom_,24);
    clampPdfOffset();
}
void Canvas::zoomAt(QPointF pos, double factor) {
    finishEditing();
    activePdf_=pdfAt(pos);
    const QPointF anchor=world(pos);
    if(activePdf_) {
        pdfFitWidth_=false;
        pdfZoom_=std::clamp(pdfZoom_*factor,0.05,4.0);
        pdfOffset_=pos-anchor*pdfZoom_;
        clampPdfOffset();
    } else {
        zoom_=std::clamp(zoom_*factor,0.05,16.0);
        offset_=pos-QPointF(pdfOpen_?splitPosition():0,0)-anchor*zoom_;
    }
    if(connectorTool() && connectorHovered_) {hoverWorld_=world(pos);snapPreview_=findAnchor(hoverWorld_);}
    interacted_=true;refresh();
}
void Canvas::zoomBy(double factor) { zoomAt({(width()+(pdfOpen_?splitPosition():0))/2,height()/2},factor); }
void Canvas::zoomPdfBy(double factor) { if(pdfOpen_) zoomAt({splitPosition()/2,height()/2},factor); }
void Canvas::home() { finishEditing(); zoom_=1;offset_={};if(pdfOpen_) fitPdf();connectorHovered_=false;snapPreview_={};refresh(); }
void Canvas::geometryChange(const QRectF &a, const QRectF &b) { QQuickItem::geometryChange(a,b);if(pdfOpen_) {clampPdfOffset();pdfRenderTimer_.start();emit changed();}update(); }
QPointF Canvas::anchorPoint(const Object &object, int index) const {
    QRectF r=object.rect.normalized();
    if(index<0 || index>7) return r.center();
    if(object.kind=="ellipse") {
        double angle=(index-3)*6.28318530718/8;
        return r.center()+QPointF(std::cos(angle)*r.width()/2,std::sin(angle)*r.height()/2);
    }
    QPolygonF polygon=shapePolygon(isShapeKind(object.kind)?object.kind:QStringLiteral("rect"),r);
    int vertex=index/2;
    return index%2?(polygon[vertex]+polygon[(vertex+1)%4])/2:polygon[vertex];
}
QPointF Canvas::endpoint(QUuid id, int anchor, QPointF fallback) const {
    if (!id.isNull()) for (const auto &o : objects_) if (o.id == id) return anchorPoint(o,anchor);
    return fallback;
}
QPointF Canvas::connectorPoint(const Object &object, int end) const {
    if(object.points.size()<2) return {};
    return end==0?endpoint(object.from,object.fromAnchor,object.points.first()):
                  endpoint(object.to,object.toAnchor,object.points.last());
}
Canvas::Anchor Canvas::findAnchor(QPointF p, bool allowInside) const {
    // TODO: потом прикрутить пространственный индекс, пока обычный перебор вывозит.
    Anchor result{{},-1,p};
    double best=16/activeZoom();
    for(int i=objects_.size()-1;i>=0;--i) {
        const auto &o=objects_[i];
        if(o.pdfLayer!=activePdf_ || o.pdfPage || !isAnchorTarget(o.kind)) continue;
        if(!bounds(o).adjusted(-best,-best,best,best).contains(p)) continue;
        for(int anchor=0;anchor<8;++anchor) {
            QPointF candidate=anchorPoint(o,anchor);
            double distance=QLineF(p,candidate).length();
            if(distance<best) {best=distance;result={o.id,anchor,candidate,true};}
        }
    }
    if(result.attached()||!allowInside) return result;
    // Click-to-connect also accepts clicks inside a figure, selecting its nearest anchor.
    for(int i=objects_.size()-1;i>=0;--i) {
        const auto &o=objects_[i];
        if(o.pdfLayer!=activePdf_ || o.pdfPage || !isAnchorTarget(o.kind)||!o.rect.normalized().contains(p)) continue;
        if(isShapeKind(o.kind)&&!shapePolygon(o.kind,o.rect).containsPoint(p,Qt::OddEvenFill)) continue;
        double nearest=std::numeric_limits<double>::max();
        for(int anchor=0;anchor<8;++anchor) {
            QPointF candidate=anchorPoint(o,anchor);
            double distance=QLineF(p,candidate).length();
            if(distance<nearest) {nearest=distance;result={o.id,anchor,candidate};}
        }
        break;
    }
    return result;
}
Canvas::Anchor Canvas::orientAnchor(const Anchor &anchor, QPointF toward) const {
    if(!anchor.attached()||anchor.precise) return anchor;
    Anchor result=anchor;
    for(const auto &object:objects_) if(object.id==anchor.id) {
        double nearest=std::numeric_limits<double>::max();
        for(int i=0;i<8;++i) {
            QPointF candidate=anchorPoint(object,i);
            double distance=QLineF(candidate,toward).length();
            if(distance<nearest) {nearest=distance;result.index=i;result.point=candidate;}
        }
        break;
    }
    return result;
}
void Canvas::assignEndpoint(Object &object, int end, const Anchor &anchor) {
    if(object.points.size()<2) return;
    if(end==0) {object.from=anchor.id;object.fromAnchor=anchor.index;object.points.first()=anchor.point;}
    else {object.to=anchor.id;object.toAnchor=anchor.index;object.points.last()=anchor.point;}
    ++object.revision;
}
void Canvas::resetConnectorPreview() {
    pendingConnector_=false;connectorHovered_=false;pendingStart_={};snapPreview_={};endpointDrag_=-1;
}
QRectF Canvas::bounds(const Object &o) const {
    if (isConnectorKind(o.kind) && o.points.size() >= 2)
        return QRectF(connectorPoint(o,0),connectorPoint(o,1)).normalized().adjusted(-12,-12,12,12);
    if (o.kind == "pen" && !o.points.empty()) {
        double x = o.points[0].x(), y = o.points[0].y(), r=x, b=y;
        for (auto p : o.points) { x=std::min(x,p.x()); y=std::min(y,p.y()); r=std::max(r,p.x()); b=std::max(b,p.y()); }
        double padding=std::max(2.0,o.strokeWidth/2);
        return QRectF(QPointF(x,y),QPointF(r,b)).adjusted(-padding,-padding,padding,padding);
    }
    if(isShapeKind(o.kind)) {
        double padding=o.outlineColor.alpha()>0?o.outlineWidth/2:0;
        return o.rect.normalized().adjusted(-padding,-padding,padding,padding);
    }
    return o.rect.normalized();
}
int Canvas::hit(QPointF p, bool lockedOnly) const {
    auto tolerance = 7/activeZoom();
    for (int i=objects_.size()-1;i>=0;--i) {
        auto &o=objects_[i];
        if(o.pdfLayer!=activePdf_ || o.pdfPage || o.locked!=lockedOnly) continue;
        if (!bounds(o).adjusted(-tolerance,-tolerance,tolerance,tolerance).contains(p)) continue;
        if(lockedOnly) return i;
        if (isConnectorKind(o.kind) && o.points.size()>=2) {
            if(distanceToSegment(p,connectorPoint(o,0),connectorPoint(o,1))<=tolerance) return i;
        } else if(o.kind=="pen") {
            for(int j=1;j<o.points.size();++j) if(distanceToSegment(p,o.points[j-1],o.points[j])<=tolerance+o.strokeWidth/2) return i;
        } else if(isShapeKind(o.kind)) {
            const auto polygon=shapePolygon(o.kind,o.rect);
            if(polygon.containsPoint(p,Qt::OddEvenFill)) return i;
            double edgeTolerance=tolerance+(o.outlineColor.alpha()>0?o.outlineWidth/2:0);
            for(int j=0;j<polygon.size();++j)
                if(distanceToSegment(p,polygon[j],polygon[(j+1)%polygon.size()])<=edgeTolerance) return i;
        } else return i;
    }
    return -1;
}
void Canvas::eraseAlong(QPointF from, QPointF to) {
    const double radius=10/activeZoom();
    const QRectF swept=QRectF(from,to).normalized().adjusted(-radius,-radius,radius,radius);
    auto oldSize=objects_.size();
    objects_.erase(std::remove_if(objects_.begin(),objects_.end(),[&](const Object &object) {
        if(object.pdfLayer!=activePdf_ || object.locked || object.kind!="pen" || !bounds(object).intersects(swept)) return false;
        const double tolerance=radius+object.strokeWidth/2;
        for(int i=1;i<object.points.size();++i)
            if(segmentDistance(from,to,object.points[i-1],object.points[i])<=tolerance) return true;
        return false;
    }),objects_.end());
    if(objects_.size()!=oldSize) gestureChanged_=true;
}
void Canvas::finishLasso() {
    clearSelection();
    if(lassoPoints_.size()>=3) {
        QPainterPath area;
        area.addPolygon(QPolygonF(lassoPoints_));
        area.closeSubpath();
        const QRectF region=area.boundingRect();
        for(const auto &object:objects_) {
            if(object.pdfLayer!=activePdf_ || object.locked) continue;
            QRectF r=bounds(object);
            if(!region.intersects(r)) continue;
            QPainterPath outline;
            if(object.kind=="pen" || isConnectorKind(object.kind)) {
                if(object.points.empty()) continue;
                if(isConnectorKind(object.kind) && object.points.size()>=2) {
                    outline.moveTo(connectorPoint(object,0));
                    outline.lineTo(connectorPoint(object,1));
                } else {
                    outline.moveTo(object.points.first());
                    for(int i=1;i<object.points.size();++i) outline.lineTo(object.points[i]);
                }
                QPainterPathStroker stroker;
                stroker.setWidth(object.kind=="pen"?object.strokeWidth:2.4);
                stroker.setCapStyle(Qt::RoundCap);
                outline=stroker.createStroke(outline);
                if(outline.isEmpty()) outline.addEllipse(object.points.first(),object.strokeWidth/2,object.strokeWidth/2);
            } else if(isShapeKind(object.kind)) {
                outline.addPolygon(shapePolygon(object.kind,object.rect));
                outline.closeSubpath();
            }
            else outline.addRect(r);
            if(area.intersects(outline)) multiSelection_.insert(object.id);
        }
    }
    if(multiSelection_.size()==1) {
        auto id=*multiSelection_.begin();
        for(int i=0;i<objects_.size();++i) if(objects_[i].id==id) {selected_=i;break;}
        multiSelection_.clear();
    }
    lassoPoints_.clear();
    lassoing_=false;
    tool_="select";
    restoreToolCursor();
    refresh();
}
bool Canvas::appendImage(const QImage &source, QPointF canvasPosition) {
    if(source.isNull()) return false;
    QImage image=source;
    if(image.width()>maxImageDimension || image.height()>maxImageDimension)
        image=image.scaled(maxImageDimension,maxImageDimension,Qt::KeepAspectRatio,Qt::SmoothTransformation);
    image=image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(1);
    QByteArray png;
    QBuffer buffer(&png);
    if(!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer,"PNG")) return false;
    // The bitmap and its encoded payload are implicitly shared by undo history.
    Object object;
    object.kind="image";
    object.pdfLayer=pdfAt(canvasPosition);
    object.bitmap=image;
    object.imagePng=png;
    object.color=Qt::transparent;
    QSizeF size=image.size();
    const double scale=paneZoom(object.pdfLayer);
    const double paneWidth=pdfOpen_?(object.pdfLayer?splitPosition():width()-splitPosition()):width();
    double fit=std::min({1.0, std::max(120.0,paneWidth*0.55)/size.width()/scale,
                         std::max(120.0,height()*0.65)/size.height()/scale});
    size*=fit;
    QPointF center=worldIn(canvasPosition,object.pdfLayer);
    object.rect=QRectF(center-QPointF(size.width()/2,size.height()/2),size);
    objects_.append(std::move(object));
    return true;
}
bool Canvas::insertImage(const QImage &image, QPointF canvasPosition) {
    finishEditing();
    checkpoint();
    if(!appendImage(image,canvasPosition)) {before_.clear();return false;}
    clearSelection();
    selected_=objects_.size()-1;activePdf_=objects_[selected_].pdfLayer;
    tool_="select"; resetConnectorPreview(); interacted_=true;
    commit();restoreToolCursor();refresh();return true;
}
bool Canvas::pasteImage() {
    finishEditing();
    const QMimeData *mime=QGuiApplication::clipboard()->mimeData();
    if(!mime) return false;
    QPointF pos(pdfOpen_?(activePdf_?splitPosition()/2:(width()+splitPosition())/2):width()/2,height()/2);
    if(window()) {
        QPointF cursor=mapFromScene(window()->mapFromGlobal(QCursor::pos()));
        if(contains(cursor) && cursor.x()>82 && cursor.x()<width()-64) pos=cursor;
    }
    bool inserted=pasteImageData(*mime,pos);
    if(inserted) forceActiveFocus();
    return inserted;
}
bool Canvas::pasteImageData(const QMimeData &mime, QPointF pos) {
    finishEditing();
    if(mime.hasImage()) {
        QVariant data=mime.imageData();
        QImage image=qvariant_cast<QImage>(data);
        if(image.isNull() && data.canConvert<QPixmap>()) image=qvariant_cast<QPixmap>(data).toImage();
        if(!image.isNull() && insertImage(image,pos)) return true;
    }
    checkpoint();
    int added=0;
    for(const QUrl &url:mime.urls()) {
        if(!url.isLocalFile()) continue;
        QImageReader reader(url.toLocalFile());
        if(!reader.canRead()) continue;
        reader.setAutoTransform(true);
        QSize size=reader.size();
        if(size.width()>maxImageDimension || size.height()>maxImageDimension)
            reader.setScaledSize(size.scaled(maxImageDimension,maxImageDimension,Qt::KeepAspectRatio));
        if(appendImage(reader.read(),pos+QPointF(added*24,added*24))) ++added;
    }
    if(!added) {before_.clear();emit error("В буфере обмена нет изображения.");return false;}
    clearSelection();
    if(added==1) {selected_=objects_.size()-1;activePdf_=objects_[selected_].pdfLayer;}
    else for(int i=objects_.size()-added;i<objects_.size();++i) multiSelection_.insert(objects_[i].id);
    tool_="select"; resetConnectorPreview(); interacted_=true;
    commit();restoreToolCursor();refresh();return true;
}
void Canvas::finishLaserStroke() {
    if(laserButton_==Qt::NoButton || laserStrokes_.isEmpty() || laserStrokes_.last().fadeStart>=0) return;
    laserStrokes_.last().fadeStart=laserClock_.elapsed();
    laserTimer_.start();update();
}
void Canvas::mousePressEvent(QMouseEvent *e) {
    if(penButton_!=Qt::NoButton || laserButton_!=Qt::NoButton) return;
    if(e->modifiers().testFlag(Qt::AltModifier) && !moving_ && !creating_ && !panning_ && !lassoing_ && !erasing_) {
        forceActiveFocus();
        if(laserStrokes_.size()>=12) laserStrokes_.removeFirst();
        laserStrokes_.append(LaserStroke{{e->position()}});
        laserButton_=e->button();
        e->accept();update();return;
    }
    const bool rightPen=tool_=="pen" && e->button()==Qt::RightButton;
    finishEditing();
    forceActiveFocus(); last_=e->position();
    const bool nextPdf=pdfAt(last_);
    if(pendingConnector_ && nextPdf!=activePdf_) resetConnectorPreview();
    activePdf_=nextPdf;origin_=world(last_);gestureChanged_=false;
    if(e->button()==Qt::RightButton && !rightPen) {
        int target=hit(origin_,true);
        if(target>=0) emit unlockRequested(objects_[target].id.toString(),last_.x(),last_.y());
        else if(pendingConnector_) {resetConnectorPreview();refresh();}
        return;
    }
    if(e->button()==Qt::MiddleButton || space_ || tool_=="hand") {
        panning_=true;connectorHovered_=false;snapPreview_={};setCursor(Qt::ClosedHandCursor); return;
    }
    if(tool_=="eraser") {
        clearSelection();
        checkpoint(); erasing_=true; interacted_=true;
        eraseAlong(origin_,origin_); refresh(); return;
    }
    if(tool_=="lasso") {
        clearSelection();
        lassoPoints_={origin_}; lassoing_=true; interacted_=true;
        refresh(); return;
    }
    if(tool_=="select") {
        int target=hit(origin_);
        if(!multiSelection_.empty()) {
            if(selectionPdf()==activePdf_ && ((target>=0 && multiSelection_.contains(objects_[target].id)) || (target<0 && selectionBounds().contains(origin_)))) {
                checkpoint();moving_=true;return;
            }
            clearSelection();
        }
        if(selected() && objects_[selected_].pdfLayer==activePdf_) {
            auto &o=objects_[selected_];
            if(isConnectorKind(o.kind) && o.points.size()>=2) {
                double startDistance=QLineF(screen(connectorPoint(o,0)),last_).length();
                double endDistance=QLineF(screen(connectorPoint(o,1)),last_).length();
                if(std::min(startDistance,endDistance)<=12) {
                    endpointDrag_=startDistance<endDistance?0:1;
                    checkpoint();moving_=true;snapPreview_={};return;
                }
            } else if(o.kind!="pen") {
                QRectF r=o.rect.normalized();
                QPointF corners[]={r.topLeft(),r.topRight(),r.bottomRight(),r.bottomLeft()};
                for(int i=0;i<4;i++) {
                    if(QLineF(screen(corners[i]),last_).length()<=11) {
                        resizeCorner_=i; resizeAnchor_=corners[(i+2)%4]; resizeOriginalSize_=r.size();
                        checkpoint(); moving_=true; return;
                    }
                }
            }
        }
        selected_=target;
        if(selected()) { checkpoint(); moving_=true; }
        refresh(); return;
    }
    if(connectorTool()) {
        Anchor next=findAnchor(origin_,true);
        if(pendingConnector_) {
            Anchor start=orientAnchor(pendingStart_,origin_);
            Anchor end=orientAnchor(next,start.point);
            start=orientAnchor(start,end.point);
            if(QLineF(start.point,end.point).length()*activeZoom()<2) {resetConnectorPreview();clearSelection();refresh();return;}
            checkpoint();
            Object o; o.kind=tool_; o.pdfLayer=activePdf_; o.color=objectInk();
            o.points={start.point,end.point};
            assignEndpoint(o,0,start);assignEndpoint(o,1,end);
            objects_.append(o);clearSelection();resetConnectorPreview();interacted_=true;commit();refresh();return;
        }
        checkpoint();
        clearSelection();
        pendingStart_=next;
        Object draft;draft.kind=tool_;draft.pdfLayer=activePdf_;draft.color=objectInk();
        draft.points={next.point,next.point};
        assignEndpoint(draft,0,next);
        objects_.append(draft);selected_=objects_.size()-1;creating_=true;interacted_=true;
        snapPreview_=next;hoverWorld_=origin_;refresh();return;
    }
    checkpoint();
    Object o; o.kind=tool_; o.pdfLayer=activePdf_; o.color=ink_;
    if(tool_=="text") { o.rect=QRectF(origin_,QSizeF(240,42)); o.color=textInk_.isValid()?textInk_:QColor(dark_?"#E6E0E9":"#1D1B20"); }
    else if(tool_=="pen") { penButton_=e->button(); o.points={origin_,origin_}; o.color=rightPen?rightPenColor_:markerColor(); o.strokeWidth=penWidth_; }
    else if(isShapeKind(tool_)) {
        o.rect=QRectF(origin_,tool_=="square"?QSizeF(120,120):QSizeF(120,84));
        o.fillColor=Qt::transparent;
        o.outlineColor=shapeStroke();
        o.outlineWidth=2.0;
    } else { o.rect=QRectF(origin_,QSizeF(120,84)); }
    objects_.append(o); selected_=objects_.size()-1; creating_=true; interacted_=true; refresh();
}
void Canvas::mouseMoveEvent(QMouseEvent *e) {
    if(laserButton_!=Qt::NoButton) {
        if(!e->modifiers().testFlag(Qt::AltModifier)) finishLaserStroke();
        else if(!laserStrokes_.isEmpty() && laserStrokes_.last().fadeStart<0) {
            auto &points=laserStrokes_.last().points;
            if(QLineF(points.last(),e->position()).length()>=1) {
                if(points.size()>=4096) points.remove(0,1024);
                points.append(e->position());update();
            }
        }
        e->accept();return;
    }
    QPointF p=e->position();
    const bool movableSelection=selected() && (!isConnectorKind(objects_[selected_].kind) || (objects_[selected_].from.isNull() && objects_[selected_].to.isNull()));
    const bool transferring=moving_ && resizeCorner_<0 && endpointDrag_<0 && (movableSelection || !multiSelection_.empty());
    const bool targetPdf=transferring?pdfAt(p):activePdf_;
    QPointF w=worldIn(p,targetPdf),delta=w-world(last_);
    if(panning_) {
        if (p != last_) interacted_=true;
        if(activePdf_) {pdfOffset_+=p-last_;clampPdfOffset();}
        else offset_+=p-last_;
    }
    else if(erasing_) eraseAlong(world(last_),w);
    else if(lassoing_) {
        if(QLineF(lassoPoints_.last(),w).length()>2/activeZoom()) lassoPoints_.append(w);
    }
    else if(moving_ && !multiSelection_.empty()) {
        if(!delta.isNull()) {
            for(auto &o:objects_) if(!o.locked && multiSelection_.contains(o.id) && (!isConnectorKind(o.kind) || (o.from.isNull() && o.to.isNull()))) {
                o.rect.translate(delta);
                o.pdfLayer=targetPdf;
                for(auto &point:o.points) point+=delta;
                ++o.revision;
                gestureChanged_=true;
            }
        }
    }
    else if(moving_ && selected()) {
        if(delta.isNull()) return;
        auto &o=objects_[selected_];
        if(endpointDrag_>=0 && isConnectorKind(o.kind)) {
            hoverWorld_=w;connectorHovered_=true;
            snapPreview_=findAnchor(w);
            assignEndpoint(o,endpointDrag_,snapPreview_);
            gestureChanged_=true;
        } else if(resizeCorner_>=0) {
            const QPointF d=w-resizeAnchor_;
            const double originalWidth=std::max(1.0,resizeOriginalSize_.width());
            const double originalHeight=std::max(1.0,resizeOriginalSize_.height());
            const double minWidth=std::min(20.0,originalWidth),minHeight=std::min(20.0,originalHeight);
            double width=std::max(std::abs(d.x()),minWidth);
            double height=std::max(std::abs(d.y()),minHeight);
            if(!e->modifiers().testFlag(Qt::ShiftModifier)) {
                const double factor=std::max({minWidth/originalWidth,minHeight/originalHeight,
                    (std::abs(d.x())*originalWidth+std::abs(d.y())*originalHeight)/(originalWidth*originalWidth+originalHeight*originalHeight)});
                width=originalWidth*factor;height=originalHeight*factor;
            }
            const QPointF corner=resizeAnchor_+QPointF(std::copysign(width,d.x()),std::copysign(height,d.y()));
            o.rect=QRectF(resizeAnchor_,corner).normalized();
            ++o.revision;
            gestureChanged_=true;
        } else if(!isConnectorKind(o.kind) || (o.from.isNull() && o.to.isNull())) {
            o.rect.translate(delta);
            o.pdfLayer=targetPdf;
            for(auto &point:o.points) point+=delta;
            ++o.revision;
            gestureChanged_=true;
        }
    } else if(creating_ && selected()) {
        auto &o=objects_[selected_];
        if(o.kind=="pen") { if (QLineF(o.points.last(),w).length()>1/activeZoom()) o.points.append(w); }
        else if(isConnectorKind(o.kind)) {
            hoverWorld_=w;connectorHovered_=true;
            snapPreview_=findAnchor(w);
            Anchor start=orientAnchor(pendingStart_,snapPreview_.point);
            assignEndpoint(o,0,start);assignEndpoint(o,1,snapPreview_);
            if(QLineF(origin_,w).length()*activeZoom()>=4) gestureChanged_=true;
        }
        else if(QLineF(origin_,w).length()>5/activeZoom()) {
            o.rect=o.kind=="square"?squareFrom(origin_,w):QRectF(origin_,w).normalized();
            if(o.kind=="text") {
                o.rect.setWidth(std::max(32.0,o.rect.width()));
                o.rect.setHeight(std::max(42.0,o.rect.height()));
            }
        }
        ++o.revision;
    }
    if(transferring && activePdf_!=targetPdf) {activePdf_=targetPdf;detachForeignLinks();}
    last_=p; refresh();
}
void Canvas::mouseReleaseEvent(QMouseEvent *e) {
    if(laserButton_!=Qt::NoButton) {
        if(e->button()==laserButton_) {finishLaserStroke();laserButton_=Qt::NoButton;}
        e->accept();return;
    }
    if(penButton_!=Qt::NoButton) {
        if(e->button()!=penButton_) return;
        if(creating_ && selected() && objects_[selected_].kind=="pen") {
            auto &stroke=objects_[selected_];
            const QPointF end=world(e->position());
            if(stroke.points.last()!=end) {stroke.points.append(end);++stroke.revision;}
        }
        penButton_=Qt::NoButton;
    } else if(e->button()==Qt::RightButton && !panning_) return;
    if(panning_) {panning_=false; restoreToolCursor(); return;}
    if(erasing_) {
        eraseAlong(world(last_),world(e->position()));
        erasing_=false;
        if(gestureChanged_) commit(); else before_.clear();
        refresh();return;
    }
    if(lassoing_) {
        lassoPoints_.append(world(e->position()));
        finishLasso();return;
    }
    if(creating_ && selected() && isConnectorKind(objects_[selected_].kind)) {
        QPointF release=world(e->position());
        bool dragged=gestureChanged_||QLineF(origin_,release).length()*activeZoom()>=4;
        if(!dragged) {
            objects_.removeAt(selected_);clearSelection();creating_=false;before_.clear();
            pendingConnector_=true;connectorHovered_=false;snapPreview_=pendingStart_;refresh();return;
        }
        auto &o=objects_[selected_];
        Anchor end=findAnchor(release);
        Anchor start=orientAnchor(pendingStart_,end.point);
        assignEndpoint(o,0,start);assignEndpoint(o,1,end);
        if(QLineF(start.point,end.point).length()*activeZoom()<2) {objects_.removeAt(selected_);before_.clear();}
        else commit();
        creating_=false;clearSelection();resetConnectorPreview();refresh();return;
    }
    if(moving_ && selected() && endpointDrag_>=0) {
        if(gestureChanged_) {Anchor end=findAnchor(world(e->position()));assignEndpoint(objects_[selected_],endpointDrag_,end);commit();}
        else before_.clear();
        moving_=false;resetConnectorPreview();refresh();return;
    }
    if(moving_ || creating_) {
        bool wasCreating=creating_;
        bool edit=creating_ && selected() && objects_[selected_].kind=="text";
        bool changed=creating_ || gestureChanged_;
        moving_=creating_=false; resizeCorner_=-1;
        if(edit && objects_[selected_].kind=="text") freshTextId_=objects_[selected_].id;
        else if(changed) commit(); else before_.clear();
        if(wasCreating && !edit) selected_=-1;
        refresh();
        if(edit) { tool_="select"; refresh(); editSelected(); }
    }
}
void Canvas::mouseUngrabEvent() {
    finishLaserStroke();laserButton_=Qt::NoButton;
    if(penButton_!=Qt::NoButton) {
        penButton_=Qt::NoButton;
        if(creating_ && selected() && objects_[selected_].kind=="pen") {
            creating_=false;
            clearSelection();commit();refresh();
        }
    }
    QQuickItem::mouseUngrabEvent();
}
void Canvas::mouseDoubleClickEvent(QMouseEvent *e) {
    if(tool_=="pen" || e->modifiers().testFlag(Qt::AltModifier)) {mousePressEvent(e);return;}
    if(tool_=="select") { activePdf_=pdfAt(e->position());clearSelection(); selected_=hit(world(e->position())); refresh(); editSelected(); }
}
void Canvas::hoverMoveEvent(QHoverEvent *e) {
    if(connectorTool() && !creating_ && !moving_) {
        const bool nextPdf=pdfAt(e->position());
        if(pendingConnector_ && nextPdf!=activePdf_) resetConnectorPreview();
        activePdf_=nextPdf;hoverWorld_=world(e->position());snapPreview_=findAnchor(hoverWorld_);connectorHovered_=true;update();
    }
    QQuickItem::hoverMoveEvent(e);
}
void Canvas::hoverLeaveEvent(QHoverEvent *e) {
    connectorHovered_=false;
    if(!creating_ && endpointDrag_<0) {snapPreview_={};update();}
    QQuickItem::hoverLeaveEvent(e);
}
void Canvas::wheelEvent(QWheelEvent *e) {
    // Обычное колесо двигает холст. Зум по Ctrl, чтобы случайно не менять масштаб.
    const double angle=e->angleDelta().y();
    const double pixels=e->pixelDelta().y();
    if(e->modifiers().testFlag(Qt::ControlModifier)) {
        const double delta=angle!=0 ? angle : pixels;
        if(delta!=0) zoomAt(e->position(),std::pow(1.0018,delta));
    } else {
        const double delta=pixels!=0 ? pixels : angle*(80.0/120.0);
        if(delta!=0) {
            finishEditing();
            activePdf_=pdfAt(e->position());
            if(activePdf_) {pdfOffset_.ry()+=delta;clampPdfOffset();}
            else offset_.ry()+=delta;
            interacted_=true;
            if(connectorTool() && connectorHovered_) {
                hoverWorld_=world(e->position());
                snapPreview_=findAnchor(hoverWorld_);
            }
            refresh();
        }
    }
    e->accept();
}
void Canvas::keyPressEvent(QKeyEvent *e) {
    if(pdfOpen_ && (e->key()==Qt::Key_PageDown || e->key()==Qt::Key_PageUp)) {
        goToPdfPage(pdfCurrentPage()+(e->key()==Qt::Key_PageDown?1:-1));e->accept();return;
    }
    if(e->key()==Qt::Key_Space) {space_=true; setCursor(Qt::OpenHandCursor); e->accept(); return;}
    if(e->key()==Qt::Key_Delete || e->key()==Qt::Key_Backspace) {removeSelection(); return;}
    if(e->key()==Qt::Key_Escape) {
        if(lassoing_) {lassoing_=false;lassoPoints_.clear();}
        if(creating_ && selected() && isConnectorKind(objects_[selected_].kind)) {objects_.removeAt(selected_);creating_=false;before_.clear();}
        if(moving_ && endpointDrag_>=0) {objects_=before_;before_.clear();moving_=false;++sceneEpoch_;}
        clearSelection();resetConnectorPreview();setTool("select");refresh();return;
    }
    if(e->key()==Qt::Key_L && e->modifiers().testFlag(Qt::ControlModifier)) {lockSelection();e->accept();return;}
    if(e->matches(QKeySequence::Paste)) {pasteImage();e->accept();return;}
    if(e->matches(QKeySequence::Undo)) {undo(); return;}
    if(e->matches(QKeySequence::Redo)) {redo(); return;}
    QQuickItem::keyPressEvent(e);
}
void Canvas::keyReleaseEvent(QKeyEvent *e) {
    if(e->key()==Qt::Key_Alt && laserButton_!=Qt::NoButton) {finishLaserStroke();e->accept();return;}
    if(e->key()==Qt::Key_Space) {space_=false; if(!panning_) restoreToolCursor(); e->accept(); return;}
    QQuickItem::keyReleaseEvent(e);
}
QSGNode *Canvas::updatePaintNode(QSGNode *old, UpdatePaintNodeData *) {
    auto outer=old?static_cast<RenderRoot*>(old):new RenderRoot;
    const double divider=pdfOpen_?splitPosition():0;
    const QRectF leftRect(0,0,divider,height()),rightRect(divider,0,width()-divider,height());
    outer->leftClip->setClipRect(leftRect);outer->rightClip->setClipRect(rightRect);
    auto renderPane=[&](RenderPane *root,bool pdf,const QRectF &viewport) {
    const double scale=paneZoom(pdf);
    const QPointF origin=paneOffset(pdf);
    auto screen=[&](QPointF p){return screenIn(p,pdf);};
    if(root->epoch!=sceneEpoch_) {
        clearChildren(root->world); root->cache.clear(); root->order.clear(); root->epoch=sceneEpoch_;
    }
    clearChildren(root->grid);
    if(pdf) root->grid->appendChildNode(new QSGSimpleRectNode(viewport,dark_?QColor("#211F24"):QColor("#E9E7EB")));
    else {
        Points dots;
        double step=24*scale;
        while(step<18) step*=2;
        while(step>70) step/=2;
        double startX=viewport.left()+std::fmod(origin.x()-viewport.left(),step);if(startX<viewport.left()) startX+=step;
        double startY=std::fmod(origin.y(),step);if(startY<0) startY+=step;
        for(double x=startX;x<viewport.right();x+=step) for(double y=startY;y<viewport.bottom();y+=step)
            quad(dots,{x-.65,y-.65},{x+.65,y-.65},{x+.65,y+.65},{x-.65,y+.65});
        root->grid->appendChildNode(mesh(dots,gridColor_));
    }
    QMatrix4x4 mat;mat.translate(origin.x(),origin.y());mat.scale(scale,scale);root->world->setMatrix(mat);
    QRectF visible(worldIn(viewport.topLeft(),pdf),worldIn(viewport.bottomRight(),pdf));
    visible=visible.adjusted(-20/scale,-20/scale,20/scale,20/scale);
    QSet<QUuid> retained;
    QVector<QUuid> order;
    for(const auto &o:objects_) {
        if(viewport.isEmpty() || o.pdfLayer!=pdf || !visible.intersects(bounds(o))) continue;
        retained.insert(o.id);
        order.append(o.id);
        auto node=root->cache.value(o.id,nullptr);
        if(!node) {node=new RenderObject; root->cache.insert(o.id,node); root->world->appendChildNode(node);}
        const QImage bitmap=o.pdfPage?pdfHighRes_.value(o.pdfPage,o.bitmap):o.bitmap;
        const qint64 imageKey=bitmap.cacheKey();
        if(node->ready && node->revision==o.revision && node->imageKey==imageKey && !isConnectorKind(o.kind)) continue;
        if(o.kind=="image" && node->imageNode && node->imageKey==imageKey) {
            node->imageNode->setRect(o.rect.normalized());
            node->revision=o.revision;
            continue;
        }
        clearChildren(node); node->ready=true; node->revision=o.revision;node->imageKey=imageKey;
        node->imageNode=nullptr;
        auto r=o.rect.normalized();
        if(o.kind=="image") {
            if(!bitmap.isNull()) {
                if(auto texture=window()->createTextureFromImage(bitmap)) {
                    node->imageNode=new QSGSimpleTextureNode;
                    node->imageNode->setTexture(texture);
                    node->imageNode->setOwnsTexture(true);
                    node->imageNode->setFiltering(QSGTexture::Linear);
                    node->imageNode->setRect(r);
                    node->appendChildNode(node->imageNode);
                }
            }
            if(o.pdfPage && !node->imageNode) {
                const int page=o.pdfPage;
                qWarning()<<"PDF texture creation failed for page"<<page<<bitmap.size();
                logPdfRender(QStringLiteral("Ошибка создания текстуры страницы %1 (%2×%3).").arg(page).arg(bitmap.width()).arg(bitmap.height()));
                QMetaObject::invokeMethod(this,[this,page]{emit error(QStringLiteral("Не удалось создать текстуру страницы PDF %1.").arg(page));},Qt::QueuedConnection);
            }
        } else if(o.kind=="note") {
            node->appendChildNode(new QSGSimpleRectNode(r.translated(3,4),QColor(0,0,0,28)));
            node->appendChildNode(new QSGSimpleRectNode(r,o.color));
        } else if(isShapeKind(o.kind)) {
            const auto polygon=shapePolygon(o.kind,r);
            if(o.fillColor.alpha()>0) {
                Points fill;
                for(int i=0;i<polygon.size();++i)
                    triangle(fill,r.center(),polygon[i],polygon[(i+1)%polygon.size()]);
                node->appendChildNode(mesh(fill,o.fillColor));
            }
            if(o.outlineColor.alpha()>0) {
                Points border;
                if(o.kind=="ellipse") {
                    const double half=o.outlineWidth/2;
                    constexpr int segments=96;
                    auto at=[&](int i,double padding) {
                        double a=i*6.28318530718/segments;
                        return r.center()+QPointF(std::cos(a)*std::max(0.0,r.width()/2+padding),
                                                  std::sin(a)*std::max(0.0,r.height()/2+padding));
                    };
                    for(int i=0;i<segments;++i) quad(border,at(i,half),at(i+1,half),at(i+1,-half),at(i,-half));
                } else {
                    for(int i=0;i<polygon.size();++i) {
                        line(border,polygon[i],polygon[(i+1)%polygon.size()],o.outlineWidth);
                        disc(border,polygon[i],o.outlineWidth/2);
                    }
                }
                node->appendChildNode(mesh(border,o.outlineColor));
            }
        } else if(o.kind=="pen" || isConnectorKind(o.kind)) {
            Points p;
            if(isConnectorKind(o.kind) && o.points.size()>=2) {
                auto a=connectorPoint(o,0),b=connectorPoint(o,1);
                QPointF v=b-a; double len=std::hypot(v.x(),v.y());
                if(len>1) {
                    if(!o.to.isNull() && o.toAnchor<0) for(const auto &target:objects_) if(target.id==o.to) {
                        QPointF unit=v/len; auto rect=target.rect.normalized();
                        double dx=std::abs(unit.x())>1e-8?rect.width()/2/std::abs(unit.x()):1e12;
                        double dy=std::abs(unit.y())>1e-8?rect.height()/2/std::abs(unit.y()):1e12;
                        b-=unit*std::min({dx,dy,len*.45});
                        break;
                    }
                    v=b-a; len=std::hypot(v.x(),v.y());
                    if(len>1) {
                        line(p,a,b,2.4);
                        if(o.kind=="arrow") {auto u=v/len; QPointF n(-u.y(),u.x());triangle(p,b,b-u*13+n*6,b-u*13-n*6);}
                    }
                }
            } else {
                for(int i=1;i<o.points.size();i++) line(p,o.points[i-1],o.points[i],o.strokeWidth);
                for(auto point:o.points) disc(p,point,o.strokeWidth/2);
            }
            if(!p.empty()) node->appendChildNode(mesh(p,o.color));
        }
        if((o.kind=="note" || o.kind=="text") && o.id != editingId_ && !o.text.isEmpty()) {
            QSize size(std::clamp(int(r.width()*2),1,2048),std::clamp(int(r.height()*2),1,2048));
            QImage image(size,QImage::Format_ARGB32_Premultiplied); image.fill(Qt::transparent);
            QPainter painter(&image); painter.setRenderHint(QPainter::TextAntialiasing);
            painter.scale(size.width()/std::max(1.0,r.width()),size.height()/std::max(1.0,r.height()));
            QFont f("Segoe UI"); f.setPixelSize(o.kind=="text"?20:17); painter.setFont(f);
            painter.setPen(o.kind=="note"?(o.color.lightness()>115?QColor("#25232D"):Qt::white):o.color);
            const double padX=o.kind=="text"?0:10, padY=o.kind=="text"?0:9;
            QRectF tr(padX,padY,std::max(1.0,r.width()-2*padX),std::max(1.0,r.height()-2*padY));
            painter.drawText(tr,Qt::AlignLeft|Qt::AlignTop|Qt::TextWordWrap,o.text); painter.end();
            auto texture=window()->createTextureFromImage(image);
            if(texture) {auto textNode=new QSGSimpleTextureNode; textNode->setTexture(texture); textNode->setOwnsTexture(true); textNode->setRect(r); node->appendChildNode(textNode);}
        }
    }
    for(auto it=root->cache.begin();it!=root->cache.end();) {
        if(!retained.contains(it.key())) {root->world->removeChildNode(it.value());delete it.value();it=root->cache.erase(it);}
        else ++it;
    }
    if(root->order!=order) {
        // Preserve the document's stacking order when visibility changes.
        for(const auto &id:order) {
            auto node=root->cache.value(id);
            root->world->removeChildNode(node); root->world->appendChildNode(node);
        }
        root->order=order;
    }
    clearChildren(root->selection);
    auto addAnchorIndicator=[&](QPointF position,double radius=7.0) {
        Points outer,inner;
        disc(outer,position,radius);
        disc(inner,position,radius-2.4);
        root->selection->appendChildNode(mesh(outer,selectionColor_));
        root->selection->appendChildNode(mesh(inner,dark_?QColor("#141218"):QColor("#FFFFFF")));
    };
    Points lockBackground,lockGlyph;
    for(const auto &object:objects_) if(object.pdfLayer==pdf && object.locked && !object.pdfPage && visible.intersects(bounds(object))) {
        QPointF p=screen(bounds(object).topRight())+QPointF(-8,8);
        disc(lockBackground,p,9);
        quad(lockGlyph,p+QPointF(-4,-1),p+QPointF(4,-1),p+QPointF(4,5),p+QPointF(-4,5));
        line(lockGlyph,p+QPointF(-3,-1),p+QPointF(-3,-4),1.5);
        line(lockGlyph,p+QPointF(-3,-4),p+QPointF(0,-6),1.5);
        line(lockGlyph,p+QPointF(0,-6),p+QPointF(3,-4),1.5);
        line(lockGlyph,p+QPointF(3,-4),p+QPointF(3,-1),1.5);
    }
    if(!lockBackground.empty()) {
        root->selection->appendChildNode(mesh(lockBackground,QColor("#E6E0E9")));
        root->selection->appendChildNode(mesh(lockGlyph,QColor("#322F35")));
    }
    if(selectionPdf()==pdf && hasSelection() && editingId_.isNull()) {
        if(selectedConnector()) {
            const auto &o=objects_[selected_];
            addAnchorIndicator(screen(connectorPoint(o,0)),6);
            addAnchorIndicator(screen(connectorPoint(o,1)),6);
        } else {
        QRectF r=selectionBounds();
        QRectF sr(screen(r.topLeft()),screen(r.bottomRight())); sr=sr.normalized().adjusted(-3,-3,3,3);
        Points p; auto a=sr.topLeft(),b=sr.topRight(),c=sr.bottomRight(),d=sr.bottomLeft();
        line(p,a,b,1.5);line(p,b,c,1.5);line(p,c,d,1.5);line(p,d,a,1.5);
        root->selection->appendChildNode(mesh(p,selectionColor_));
        if(selected() && !isConnectorKind(objects_[selected_].kind) && objects_[selected_].kind!="pen")
            for(auto point:{a,b,c,d}) root->selection->appendChildNode(new QSGSimpleRectNode(QRectF(point-QPointF(3,3),QSizeF(6,6)),selectionColor_));
        if(!multiSelection_.empty()) {
            Points outlines;
            for(const auto &object:objects_) if(multiSelection_.contains(object.id)) {
                auto b=bounds(object);
                QRectF s(screen(b.topLeft()),screen(b.bottomRight()));
                line(outlines,s.topLeft(),s.topRight(),1);
                line(outlines,s.topRight(),s.bottomRight(),1);
                line(outlines,s.bottomRight(),s.bottomLeft(),1);
                line(outlines,s.bottomLeft(),s.topLeft(),1);
            }
            if(!outlines.empty()) root->selection->appendChildNode(mesh(outlines,selectionColor_));
        }
        }
    }
    if(activePdf_==pdf && connectorHovered_ && (connectorTool() || endpointDrag_>=0)) {
        Anchor nearby=findAnchor(hoverWorld_,true);
        if(nearby.attached()) {
            Points markers;
            for(const auto &object:objects_) if(object.id==nearby.id) {
                for(int i=0;i<8;++i) disc(markers,screen(anchorPoint(object,i)),3.2);
                break;
            }
            if(!markers.empty()) root->selection->appendChildNode(mesh(markers,selectionColor_));
        }
    }
    if(activePdf_==pdf && pendingConnector_) {
        QPointF end=snapPreview_.attached()?snapPreview_.point:hoverWorld_;
        Anchor start=orientAnchor(pendingStart_,connectorHovered_?end:pendingStart_.point);
        if(connectorHovered_) {
            Points guide;
            QPointF a=screen(start.point),b=screen(end);
            line(guide,a,b,2);
            if(tool_=="arrow" && QLineF(a,b).length()>12) {
                QPointF u=(b-a)/QLineF(a,b).length();QPointF n(-u.y(),u.x());
                triangle(guide,b,b-u*11+n*5,b-u*11-n*5);
            }
            root->selection->appendChildNode(mesh(guide,selectionColor_));
        }
        addAnchorIndicator(screen(start.point));
    }
    if(activePdf_==pdf && creating_ && selected() && isConnectorKind(objects_[selected_].kind) && objects_[selected_].from.isNull()==false)
        addAnchorIndicator(screen(connectorPoint(objects_[selected_],0)));
    if(activePdf_==pdf && snapPreview_.attached() && (connectorHovered_ || creating_ || endpointDrag_>=0))
        addAnchorIndicator(screen(snapPreview_.point),8);
    if(activePdf_==pdf && lassoing_ && lassoPoints_.size()>1) {
        Points path;
        for(int i=1;i<lassoPoints_.size();++i) line(path,screen(lassoPoints_[i-1]),screen(lassoPoints_[i]),1.8);
        line(path,screen(lassoPoints_.last()),screen(lassoPoints_.first()),1);
        root->selection->appendChildNode(mesh(path,selectionColor_));
    }
    };
    renderPane(outer->left,true,leftRect);
    renderPane(outer->right,false,rightRect);
    clearChildren(outer->laser);
    const auto now=laserClock_.elapsed();
    for(const auto &stroke:laserStrokes_) {
        const double opacity=stroke.fadeStart<0?1.0:std::clamp(1.0-double(now-stroke.fadeStart)/laserFadeMs,0.0,1.0);
        if(opacity<=0) continue;
        Points glow,core;
        for(int i=1;i<stroke.points.size();++i) {
            line(glow,stroke.points[i-1],stroke.points[i],9);
            line(core,stroke.points[i-1],stroke.points[i],3);
        }
        for(const auto &p:stroke.points) {
            disc(glow,p,4.5);disc(core,p,1.5);
        }
        auto glowColor=QColor("#FF3B60"),coreColor=QColor("#FF4568");
        glowColor.setAlphaF(opacity*0.22);coreColor.setAlphaF(opacity);
        outer->laser->appendChildNode(mesh(glow,glowColor));outer->laser->appendChildNode(mesh(core,coreColor));
    }
    return outer;
}
void Canvas::resetPdfRender() {
    ++pdfGeneration_;pdfHighRes_.clear();pdfFailedResolution_.clear();pdfRepairPages_.clear();pdfRenderTimer_.stop();
}
void Canvas::requestPdfRender() {
    if(!pdfOpen_||pdfSource_.isEmpty()||pdfRendering_) return;
    const QRectF viewport(worldIn({0,0},true),worldIn({splitPosition(),height()},true));
    const double dpr=window()?window()->devicePixelRatio():1.0;
    QSet<int> visible;
    int pageIndex=-1,target=0;
    for(const auto &o:objects_) if(o.pdfPage && viewport.intersects(o.rect)) {
        visible.insert(o.pdfPage);
        const bool repair=pdfRepairPages_.contains(o.pdfPage);
        const int desired=std::min(4096,std::max(repair?std::max(o.bitmap.width(),o.bitmap.height()):0,256*int(std::ceil(std::max(o.rect.width(),o.rect.height())*pdfZoom_*dpr/256))));
        const auto cached=pdfHighRes_.value(o.pdfPage,o.bitmap);
        if(pageIndex<0 && (repair || desired>std::max(cached.width(),cached.height())*1.1) && desired>pdfFailedResolution_.value(o.pdfPage)) {
            pageIndex=o.pdfPage;target=desired;
        }
    }
    for(auto it=pdfHighRes_.begin();it!=pdfHighRes_.end();) {
        if(!visible.contains(it.key())) it=pdfHighRes_.erase(it);else ++it;
    }
    if(pageIndex<0) {update();return;}
    pdfRendering_=true;
    const uint generation=pdfGeneration_;
    auto image=std::make_shared<QImage>();
    const QByteArray source=pdfSource_;
    auto worker=QThread::create([source,image,pageIndex,target]{*image=renderPdfPage(source,pageIndex-1,target);});
    connect(worker,&QThread::finished,worker,&QObject::deleteLater);
    connect(worker,&QThread::finished,this,[this,image,generation,pageIndex,target] {
        pdfRendering_=false;
        if(pdfOpen_ && generation==pdfGeneration_) {
            if(!image->isNull()) {
                if(pdfRepairPages_.remove(pageIndex)) {
                    QByteArray png;QBuffer buffer(&png);
                    if(buffer.open(QIODevice::WriteOnly)&&image->save(&buffer,"PNG")) {
                        for(auto &o:objects_) if(o.pdfPage==pageIndex) {o.bitmap=*image;o.imagePng=png;++o.revision;break;}
                    }
                }
                pdfHighRes_[pageIndex]=std::move(*image);
            } else {
                pdfFailedResolution_[pageIndex]=target;
                emit error(QStringLiteral("Не удалось обновить страницу PDF %1. Подробности в журнале рендера.").arg(pageIndex));
            }
            update();
        }
        if(pdfOpen_) pdfRenderTimer_.start();
    });
    worker->start();
}
void Canvas::detachForeignLinks() {
    for(auto &o:objects_) if(isConnectorKind(o.kind)&&o.points.size()>=2) {
        for(int end=0;end<2;++end) {
            QUuid &id=end==0?o.from:o.to;
            if(id.isNull()) continue;
            for(const auto &target:objects_) if(target.id==id && target.pdfLayer!=o.pdfLayer) {
                id={};(end==0?o.fromAnchor:o.toAnchor)=-1;++o.revision;break;
            }
        }
    }
}
void Canvas::closePdf() {
    if(!pdfOpen_||pdfImporting_) return;
    finishEditing();
    // При закрытии документа пометки остаются на обычной доске вместе с черновиками.
    objects_.erase(std::remove_if(objects_.begin(),objects_.end(),[](const Object &o){return o.pdfPage>0;}),objects_.end());
    QRectF notes,drafts;
    for(const auto &o:objects_) {if(o.pdfLayer) notes=notes.united(bounds(o));else drafts=drafts.united(bounds(o));}
    const double shift=drafts.isEmpty()?0:drafts.right()+64-notes.left();
    for(auto &o:objects_) if(o.pdfLayer) {o.pdfLayer=false;o.rect.translate(shift,0);for(auto &point:o.points) point.rx()+=shift;++o.revision;}
    pdfOpen_=activePdf_=false;pdfSource_.clear();pdfName_.clear();resetPdfRender();
    contentRevision_=++editSerial_;
    undo_.clear();redo_.clear();before_.clear();clearSelection();resetConnectorPreview();++sceneEpoch_;refresh();
}
void Canvas::importPdf(const QUrl &url) {
    if(pdfImporting_ || !url.isLocalFile()) return;
    finishEditing();
    pdfImporting_=true;
    emit changed();
    const QString path=url.toLocalFile();
    auto result=std::make_shared<PdfImportResult>();
    auto worker=QThread::create([path,result]{*result=readPdf(path);});
    connect(worker,&QThread::finished,worker,&QObject::deleteLater);
    connect(worker,&QThread::finished,this,[this,path,result] {
        pdfImporting_=false;
        if(!result->error.isEmpty()) {emit changed();emit error(result->error);return;}
        if(result->pages.isEmpty()) {emit changed();emit error("PDF не содержит страниц.");return;}
        // PDF — неподвижный фон. Штрихи и текст остаются обычными объектами доски.
        QVector<Object> loaded;
        double y=0;
        const double center=result->pages.first().size.width()/2;
        for(int i=0;i<result->pages.size();++i) {
            auto &page=result->pages[i];
            Object object;
            object.kind="image";
            object.pdfPage=i+1;
            object.pdfLayer=true;
            object.locked=true;
            object.color=Qt::transparent;
            object.rect=QRectF(QPointF(center-page.size.width()/2,y),page.size);
            object.bitmap=std::move(page.bitmap);
            object.imagePng=std::move(page.png);
            loaded.append(std::move(object));
            y+=page.size.height()+32;
        }
        if(pdfOpen_) {
            // Заменяем документ, сохраняя прежние пометки на черновой стороне.
            closePdf();
        }
        for(auto &object:objects_) loaded.append(std::move(object));
        objects_=std::move(loaded);
        contentRevision_=++editSerial_;
        pdfOpen_=true;activePdf_=false;pdfName_=QFileInfo(path).fileName();pdfSource_=std::move(result->source);resetPdfRender();
        undo_.clear();redo_.clear();before_.clear();clearSelection();resetConnectorPreview();
        ++sceneEpoch_;interacted_=true;
        fitPdf();
        tool_="pen";restoreToolCursor();refresh();forceActiveFocus();
        emit pdfOpened(QFileInfo(path).fileName());
    });
    worker->start();
}
bool Canvas::exportPdf(const QUrl &url) {
    finishEditing();
    QVector<const Object*> pages;
    for(const auto &o:objects_) if(o.pdfPage>0) pages.append(&o);
    if(pages.isEmpty()||!url.isLocalFile()) return false;
    std::sort(pages.begin(),pages.end(),[](const Object *a,const Object *b){return a->pdfPage<b->pdfPage;});
    QSaveFile file(url.toLocalFile());
    if(!file.open(QIODevice::WriteOnly)) {emit error("Не удалось сохранить PDF.");return false;}
    bool ok=true;
    {
        QPdfWriter writer(&file);
        writer.setCreator("WHITEBOARD");writer.setResolution(96);
        auto layout=[&](const Object &page) {
            return QPageLayout(QPageSize(page.rect.size()*0.75,QPageSize::Point),QPageLayout::Portrait,QMarginsF());
        };
        writer.setPageLayout(layout(*pages.first()));
        QPainter painter;
        ok=painter.begin(&writer);
        for(int i=0;ok && i<pages.size();++i) {
            const auto &page=*pages[i];
            if(i>0) {writer.setPageLayout(layout(page));ok=writer.newPage();if(!ok) break;}
            painter.save();
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.scale(writer.width()/page.rect.width(),writer.height()/page.rect.height());
            painter.translate(-page.rect.topLeft());
            painter.setClipRect(page.rect);
            painter.fillRect(page.rect,Qt::white);
            painter.drawImage(page.rect,page.bitmap);
            for(const auto &o:objects_) {
                if(o.pdfPage || !o.pdfLayer || !page.rect.intersects(bounds(o))) continue;
                const QRectF r=o.rect.normalized();
                if(o.kind=="image") painter.drawImage(r,o.bitmap);
                else if(o.kind=="note") painter.fillRect(r,o.color);
                else if(isShapeKind(o.kind)) {
                    painter.setBrush(o.fillColor);
                    painter.setPen(QPen(o.outlineColor,o.outlineWidth,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
                    painter.drawPolygon(shapePolygon(o.kind,r));
                } else if(o.kind=="pen") {
                    painter.setPen(QPen(o.color,o.strokeWidth,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
                    if(o.points.size()>1) painter.drawPolyline(o.points.constData(),o.points.size());
                    painter.setPen(Qt::NoPen);painter.setBrush(o.color);
                    for(const auto &p:o.points) painter.drawEllipse(p,o.strokeWidth/2,o.strokeWidth/2);
                } else if(isConnectorKind(o.kind) && o.points.size()>=2) {
                    const auto a=connectorPoint(o,0),b=connectorPoint(o,1);
                    painter.setPen(QPen(o.color,2.4,Qt::SolidLine,Qt::RoundCap));painter.drawLine(a,b);
                    const double len=QLineF(a,b).length();
                    if(o.kind=="arrow" && len>1) {
                        const QPointF u=(b-a)/len,n(-u.y(),u.x());
                        painter.setPen(Qt::NoPen);painter.setBrush(o.color);painter.drawPolygon(QPolygonF{b,b-u*13+n*6,b-u*13-n*6});
                    }
                }
                if((o.kind=="note"||o.kind=="text")&&!o.text.isEmpty()) {
                    QFont font("Segoe UI");font.setPixelSize(o.kind=="text"?20:17);painter.setFont(font);
                    painter.setPen(o.kind=="note"?(o.color.lightness()>115?QColor("#25232D"):Qt::white):o.color);
                    const double x=o.kind=="text"?0:10,y=o.kind=="text"?0:9;
                    painter.drawText(r.adjusted(x,y,-x,-y),Qt::AlignLeft|Qt::AlignTop|Qt::TextWordWrap,o.text);
                }
            }
            painter.restore();
        }
        if(painter.isActive()) ok=painter.end()&&ok;
    }
    if(!ok||!file.commit()) {emit error("Не удалось сохранить PDF.");return false;}
    return true;
}
bool Canvas::save(const QUrl &url) {
    finishEditing();
    QJsonArray list;
    for(const auto &o:objects_) {
        QJsonArray points; for(auto p:o.points) points.append(pointJson(p));
        QJsonObject entry{{"id",o.id.toString()},{"kind",o.kind},{"rect",QJsonArray{o.rect.x(),o.rect.y(),o.rect.width(),o.rect.height()}},{"color",o.color.name(QColor::HexArgb)},{"text",o.text},{"points",points},{"from",o.from.toString()},{"to",o.to.toString()}};
        entry["locked"]=o.locked;
        if(o.pdfPage) entry["pdfPage"]=o.pdfPage;
        if(o.pdfLayer) entry["pdfLayer"]=true;
        if(isConnectorKind(o.kind)) {entry["fromAnchor"]=o.fromAnchor;entry["toAnchor"]=o.toAnchor;}
        if(o.kind=="pen") entry["strokeWidth"]=o.strokeWidth;
        if(isShapeKind(o.kind)) {
            entry["fill"]=o.fillColor.name(QColor::HexArgb);
            entry["outline"]=o.outlineColor.name(QColor::HexArgb);
            entry["outlineWidth"]=o.outlineWidth;
        }
        if(o.kind=="image") entry["imagePng"]=QString::fromLatin1(o.imagePng.toBase64());
        list.append(entry);
    }
    QJsonArray colors;
    for(auto color:markerColors_) colors.append(color.name(QColor::HexArgb));
    // Старый формат досок работает — не трогаем, чтобы всё открывалось как раньше.
    QJsonObject data{{"format","listen"},{"version",4},{"objects",list},{"markerColors",colors},{"markerSlot",activeMarkerSlot_},{"camera",QJsonObject{{"offset",pointJson(offset_)},{"zoom",zoom_}}}};
    data["pen"]=QJsonObject{{"width",penWidth_},{"rightColor",rightPenColor_.name(QColor::HexArgb)}};
    if(pdfOpen_) {data["version"]=5;data["pdfView"]=QJsonObject{{"name",pdfName_},{"split",splitRatio_},{"fitWidth",pdfFitWidth_},{"zoom",pdfZoom_},{"offset",pointJson(pdfOffset_)},{"source",QString::fromLatin1(pdfSource_.toBase64())}};}
    QSaveFile file(url.toLocalFile());
    auto bytes=QJsonDocument(data).toJson();
    if(bytes.size()>maxDocumentBytes) {emit error("Файл доски превышает 256 МБ.");return false;}
    if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit()) {emit error("Не удалось сохранить файл."); return false;}
    markSaved();emit changed();
    return true;
}
bool Canvas::isLocalBoardFile(const QUrl &url) const {
    if(!url.isLocalFile()) return false;
    const QFileInfo file(url.toLocalFile());
    return file.isFile() && file.suffix().compare("listen",Qt::CaseInsensitive)==0;
}

bool Canvas::load(const QUrl &url) {
    finishEditing();
    QFile file(url.toLocalFile());
    if(!file.open(QIODevice::ReadOnly)||file.size()>maxDocumentBytes) {emit error("Не удалось открыть файл.");return false;}
    QJsonParseError err; auto doc=QJsonDocument::fromJson(file.readAll(),&err); auto data=doc.object();
    int version=data.value("version").toInt();
    if(err.error!=QJsonParseError::NoError||data.value("format")!="listen"||(version<1||version>5)||!data.value("objects").isArray()) {emit error("Неподдерживаемый формат доски.");return false;}
    QVector<Object> loaded;
    for(auto item:data.value("objects").toArray()) {
        auto j=item.toObject(); auto a=j.value("rect").toArray(); Object o;
        o.id=QUuid(j.value("id").toString()); if(o.id.isNull()) o.id=QUuid::createUuid();
        o.kind=j.value("kind").toString();
        if(a.size()!=4||(!isShapeKind(o.kind)&&!isConnectorKind(o.kind)&&!QStringList{"note","text","pen","image"}.contains(o.kind))) continue;
        o.rect=QRectF(a[0].toDouble(),a[1].toDouble(),a[2].toDouble(),a[3].toDouble());
        o.color=QColor(j.value("color").toString()); if(!o.color.isValid()) o.color=ink_;
        if(isShapeKind(o.kind)) {
            if(version<3) {
                // Earlier versions stored a single solid fill.
                o.fillColor=o.color;
                o.outlineColor=Qt::transparent;
            } else {
                QColor fill(j.value("fill").toString()), outline(j.value("outline").toString());
                o.fillColor=fill.isValid()?fill:QColor(Qt::transparent);
                o.outlineColor=outline.isValid()?outline:QColor("#1D1B20");
                o.outlineWidth=std::clamp(j.value("outlineWidth").toDouble(2.0),0.5,16.0);
            }
        }
        o.text=j.value("text").toString(); for(auto p:j.value("points").toArray()) o.points.append(readPoint(p));
        if(o.kind=="pen") o.strokeWidth=std::clamp(j.value("strokeWidth").toDouble(3.2),0.5,64.0);
        if(o.kind=="image") {
            o.imagePng=QByteArray::fromBase64(j.value("imagePng").toString().toLatin1());
            QBuffer buffer(&o.imagePng);
            if(!buffer.open(QIODevice::ReadOnly)) {emit error("Не удалось прочитать изображение в доске.");return false;}
            QImageReader reader(&buffer,"PNG");
            auto size=reader.size();
            if(!size.isValid()||size.width()>maxImageDimension||size.height()>maxImageDimension) {emit error("Неподдерживаемое изображение в доске.");return false;}
            o.bitmap=reader.read();
            if(o.bitmap.isNull()) {emit error("Повреждённое изображение в доске.");return false;}
        }
        o.from=QUuid(j.value("from").toString()); o.to=QUuid(j.value("to").toString());
        o.fromAnchor=std::clamp(j.value("fromAnchor").toInt(-1),-1,7);
        o.toAnchor=std::clamp(j.value("toAnchor").toInt(-1),-1,7);
        o.pdfPage=o.kind=="image"?std::max(0,j.value("pdfPage").toInt()):0;
        o.pdfLayer=o.pdfPage || j.value("pdfLayer").toBool(false);
        o.locked=o.pdfPage || j.value("locked").toBool(false);
        ++o.revision;
        loaded.append(o);
    }
    auto colors=data.value("markerColors").toArray();
    for(int i=0;i<colors.size()&&i<int(markerColors_.size());++i) {
        QColor color(colors[i].toString());if(color.isValid()) markerColors_[i]=color;
    }
    const auto pen=data.value("pen").toObject();
    penWidth_=std::clamp(pen.value("width").toDouble(5),1.0,32.0);
    const QColor savedRight(pen.value("rightColor").toString());
    rightPenColor_=savedRight.isValid()?savedRight:QColor("#B13E54");
    activeMarkerSlot_=std::clamp(data.value("markerSlot").toInt(),0,int(markerColors_.size())-1);
    objects_=loaded; undo_.clear(); redo_.clear(); clearSelection(); resetConnectorPreview(); ++sceneEpoch_; interacted_=true;
    auto camera=data.value("camera").toObject(); offset_=readPoint(camera.value("offset"));zoom_=std::clamp(camera.value("zoom").toDouble(1),0.05,16.0);
    const auto pdfView=data.value("pdfView").toObject();
    pdfOpen_=std::any_of(objects_.begin(),objects_.end(),[](const Object &o){return o.pdfPage>0;});
    resetPdfRender();activePdf_=false;pdfName_=pdfView.value("name").toString();pdfSource_=QByteArray::fromBase64(pdfView.value("source").toString().toLatin1());
    splitRatio_=std::clamp(pdfView.value("split").toDouble(0.5),0.25,0.75);
    if(pdfOpen_&&!pdfSource_.isEmpty()) for(const auto &o:objects_) if(o.pdfPage&&isPdfBitmapBlank(o.bitmap)) pdfRepairPages_.insert(o.pdfPage);
    if(pdfOpen_) {
        if(pdfView.isEmpty()) {
            // Доски старой версии держали PDF и аннотации в одном пространстве.
            for(auto &o:objects_) o.pdfLayer=true;
            fitPdf();zoom_=1;offset_={};
        } else {pdfFitWidth_=pdfView.value("fitWidth").toBool(false);pdfZoom_=std::clamp(pdfView.value("zoom").toDouble(1),0.05,4.0);pdfOffset_=readPoint(pdfView.value("offset"));clampPdfOffset();}
    }
    contentRevision_=++editSerial_;markSaved();refresh();return true;
}
void Canvas::newBoard() { finishEditing(); objects_.clear();pdfOpen_=activePdf_=false;pdfSource_.clear();pdfName_.clear();resetPdfRender();undo_.clear();redo_.clear();clearSelection();resetConnectorPreview();++sceneEpoch_;interacted_=false;contentRevision_=++editSerial_;markSaved();home(); }
