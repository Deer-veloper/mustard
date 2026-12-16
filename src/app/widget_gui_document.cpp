/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "widget_gui_document.h"

#include "../graphics/graphics_utils.h"
#include "../gui/gui_application.h"
#include "../gui/gui_document.h"
#include "../gui/v3d_view_camera_animation.h"
#include "../qtbackend/qt_animation_backend.h"
#include "button_flat.h"
#include "theme.h"
#include "widget_clip_planes.h"
#include "widget_explode_assembly.h"
#include "widget_grid.h"
#include "widget_measure.h"
#include "widget_occ_view.h"
#include "widget_occ_view_controller.h"
#include "qtwidgets_utils.h"

#include <QtCore/QTimer>
#include <QtGui/QCursor>
#include <QtGui/QPainter>
#include <QtGui/QGuiApplication>
#include <QtWidgets/QBoxLayout>
#include <QtWidgets/QMenu>
#include <QtWidgets/QProxyStyle>
#include <QtCore/QtGlobal>
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#  include <QtGui/QShortcut>
#else
#  include <QtWidgets/QShortcut>
#endif
#include <QtWidgets/QWidgetAction>
#include <Graphic3d_Camera.hxx>
#include <Standard_Version.hxx>

namespace Mayo {

namespace {

// Provides an overlay widget to be used within 3D view
class PanelView3d : public QWidget {
public:
    using QWidget::QWidget; // Inherit QWidget constructors

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        const QRect frame = this->frameGeometry();
        const QRect surface(0, 0, frame.width(), frame.height());
        auto widgetGuiDocument = static_cast<const WidgetGuiDocument*>(this->parentWidget());
        painter.fillRect(surface, widgetGuiDocument->panelBackgroundColor());
    }    
};

// Provides style to redefine icon size of menu items
class MenuIconSizeStyle : public QProxyStyle {
public:
    void setMenuIconSize(int size) {
        m_menuIconSize = size;
    }

    int pixelMetric(QStyle::PixelMetric metric, const QStyleOption* option, const QWidget* widget) const override
    {
        if (metric == QStyle::PM_SmallIconSize && m_menuIconSize > 0)
            return m_menuIconSize;

        return QProxyStyle::pixelMetric(metric, option, widget);
    }

private:
    int m_menuIconSize = -1;
};

// Default margin to be used in widgets
const int Internal_widgetMargin = 4;

} // namespace

WidgetGuiDocument::WidgetGuiDocument(GuiDocument* guiDoc, QWidget* parent)
    : QWidget(parent),
      m_guiDoc(guiDoc),
      m_qtOccView(IWidgetOccView::create(guiDoc->v3dView(), this)),
      m_controller(new WidgetOccViewController(m_qtOccView))
{
    {
        auto layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(m_qtOccView->widget());
    }

    auto widgetBtnsContents = new QWidget;
    auto layoutBtns = new QHBoxLayout(widgetBtnsContents);
    layoutBtns->setSpacing(0);
    layoutBtns->setContentsMargins(QMargins{0, 0, 0, 0});

    m_btnFitAll = this->createViewBtn(widgetBtnsContents, Theme::Icon::Expand, tr("Fit All"));

    m_btnGrid = this->createViewBtn(widgetBtnsContents, Theme::Icon::Grid, tr("Edit Grid"));
    m_btnGrid->setCheckable(true);

    m_btnEditClipping = this->createViewBtn(widgetBtnsContents, Theme::Icon::ClipPlane, tr("Edit clip planes"));
    m_btnEditClipping->setCheckable(true);

    m_btnExplode = this->createViewBtn(widgetBtnsContents, Theme::Icon::Multiple, tr("Explode assemblies"));
    m_btnExplode->setCheckable(true);

    m_btnMeasure = this->createViewBtn(widgetBtnsContents, Theme::Icon::Measure, tr("Measure shapes\n<b>M</b>: measure minimum distance"));
    m_btnMeasure->setCheckable(true);

    m_btnProjection = this->createViewBtn(widgetBtnsContents, Theme::Icon::View3dProjectionOrtho, QString{});
    this->syncProjectionButton();

    layoutBtns->addWidget(m_btnFitAll);
    this->createMenuViewProjections(widgetBtnsContents);
    layoutBtns->addWidget(m_btnProjection);
    this->createMenuItemVisibility(widgetBtnsContents);
    layoutBtns->addWidget(m_btnGrid);
    layoutBtns->addWidget(m_btnEditClipping);
    layoutBtns->addWidget(m_btnExplode);
    layoutBtns->addWidget(m_btnMeasure);
    m_widgetBtns = this->createWidgetPanelContainer(widgetBtnsContents);

    auto gfxScene = m_guiDoc->graphicsScene();
    gfxScene->signalRedrawRequested.connectSlot([=](const OccHandle<V3d_View>& view) {
        if (view == m_qtOccView->v3dView()) {
            this->syncProjectionButton(); // Projection might have been changed from elsewhere(eg menu)
            m_qtOccView->redraw();
        }
    });
    QObject::connect(m_btnFitAll, &ButtonFlat::clicked, this, [=]{ this->fitAll(); });
    QObject::connect(m_btnProjection, &ButtonFlat::clicked, this, &WidgetGuiDocument::toggleProjection);
    QObject::connect(m_btnGrid, &ButtonFlat::checked, this, &WidgetGuiDocument::toggleWidgetGrid);
    QObject::connect(m_btnEditClipping, &ButtonFlat::checked, this, &WidgetGuiDocument::toggleWidgetClipPlanes);
    QObject::connect(m_btnExplode, &ButtonFlat::checked, this, &WidgetGuiDocument::toggleWidgetExplode);
    QObject::connect(m_btnMeasure, &ButtonFlat::checked, this, &WidgetGuiDocument::toggleWidgetMeasure);
    auto shortcutMeasure = new QShortcut(QKeySequence(Qt::Key_M), this);
    QObject::connect(shortcutMeasure, &QShortcut::activated, this, &WidgetGuiDocument::toggleMeasureMinDistance);
    m_controller->signalDynamicActionStarted.connectSlot([=]{ m_guiDoc->stopViewCameraAnimation(); });
    m_controller->signalViewScaled.connectSlot([=]{ m_guiDoc->stopViewCameraAnimation(); });
    m_controller->signalMouseButtonClicked.connectSlot([=](Aspect_VKeyMouse btn) {
        if (btn == Aspect_VKeyMouse_LeftButton && !m_guiDoc->processAction(gfxScene->currentHighlightedOwner())) {
            gfxScene->select();
            m_qtOccView->redraw();
        }
        else if (btn == Aspect_VKeyMouse_RightButton) {
            this->popupContextMenu(QCursor::pos());
        }
    });
    m_controller->signalSpaceMouseButtonPressed.connectSlot([=](Aspect_VKey key) {
        this->handleSpaceMouseButton(key);
    });
    m_controller->signalMultiSelectionToggled.connectSlot([=](bool on) {
        auto mode = on ? GraphicsScene::SelectionMode::Multi : GraphicsScene::SelectionMode::Single;
        gfxScene->setSelectionMode(mode);
    });

    m_guiDoc->viewCameraAnimation()->setBackend(std::make_unique<QtAnimationBackend>(QEasingCurve::OutExpo));
    m_guiDoc->viewCameraAnimation()->setRenderFunction([=](const OccHandle<V3d_View>& view){
        if (view == m_qtOccView->v3dView())
            m_qtOccView->redraw();
    });
    m_guiDoc->signalViewTrihedronCornerChanged.connectSlot([=](Aspect_TypeOfTriedronPosition) {
        this->layoutViewControls();
        this->layoutWidgetPanels();
        m_guiDoc->graphicsView().redraw();
    });
}

WidgetGuiDocument::~WidgetGuiDocument() = default;

Document::Identifier WidgetGuiDocument::documentIdentifier() const
{
    return m_guiDoc->document()->identifier();
}

QColor WidgetGuiDocument::panelBackgroundColor() const
{
    QColor color = mayoTheme()->color(Theme::Color::Palette_Window);
    if (m_qtOccView->supportsWidgetOpacity())
        color.setAlpha(175);

    return color;
}

void WidgetGuiDocument::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    this->layoutViewControls();
    this->layoutWidgetPanels();
}

QWidget* WidgetGuiDocument::createWidgetPanelContainer(QWidget* widgetContents)
{
    auto panel = new PanelView3d(this);
    QtWidgetsUtils::addContentsWidget(panel, widgetContents);
    panel->show();
    panel->adjustSize();
    return panel;
}

void WidgetGuiDocument::updageWidgetPanelControls(QWidget* panelWidget, ButtonFlat* btnPanel)
{
    this->exclusiveButtonCheck(btnPanel);
    if (panelWidget) {
        panelWidget->parentWidget()->setVisible(btnPanel->isChecked());
        this->layoutWidgetPanel(panelWidget);
    }
}

void adjustWidgetSize(QWidget* widget)
{
    widget->updateGeometry();
    if (static_cast<const PanelView3d*>(widget->parentWidget()))
        widget->parentWidget()->adjustSize();
}

void WidgetGuiDocument::toggleWidgetGrid(bool on)
{
    if (!m_widgetGrid && on) {
        m_widgetGrid = new WidgetGrid(m_guiDoc->graphicsView());
        auto container = this->createWidgetPanelContainer(m_widgetGrid);
        QObject::connect(
            m_widgetGrid, &WidgetGrid::sizeAdjustmentRequested,
            container, [=]{ adjustWidgetSize(m_widgetGrid); },
            Qt::QueuedConnection
        );
    }

    this->updageWidgetPanelControls(m_widgetGrid, m_btnGrid);
}

void WidgetGuiDocument::toggleWidgetClipPlanes(bool on)
{
    if (!m_widgetClipPlanes && on) {
        m_widgetClipPlanes = new WidgetClipPlanes(m_guiDoc->graphicsView());
        this->createWidgetPanelContainer(m_widgetClipPlanes);
        m_guiDoc->signalGraphicsBoundingBoxChanged.connectSlot(&WidgetClipPlanes::setRanges, m_widgetClipPlanes);
        m_widgetClipPlanes->setRanges(m_guiDoc->graphicsBoundingBox());
    }

    this->updageWidgetPanelControls(m_widgetClipPlanes, m_btnEditClipping);
}

void WidgetGuiDocument::toggleWidgetExplode(bool on)
{
    if (!m_widgetExplodeAsm && on) {
        m_widgetExplodeAsm = new WidgetExplodeAssembly(m_guiDoc);
        this->createWidgetPanelContainer(m_widgetExplodeAsm);
    }

    this->updageWidgetPanelControls(m_widgetExplodeAsm, m_btnExplode);
}

void WidgetGuiDocument::toggleWidgetMeasure(bool on)
{
    if (!m_widgetMeasure && on) {
        m_widgetMeasure = new WidgetMeasure(m_guiDoc);
        auto container = this->createWidgetPanelContainer(m_widgetMeasure);
        QObject::connect(
            m_widgetMeasure, &WidgetMeasure::sizeAdjustmentRequested,
            container, [=]{ adjustWidgetSize(m_widgetMeasure); },
            Qt::QueuedConnection
        );
    }

    if (m_widgetMeasure)
        m_widgetMeasure->setMeasureOn(on);

    this->updageWidgetPanelControls(m_widgetMeasure, m_btnMeasure);
}

void WidgetGuiDocument::toggleMeasureMinDistance()
{
    const bool measureOn = m_btnMeasure->isChecked();
    if (measureOn && m_widgetMeasure && m_widgetMeasure->measureType() == MeasureType::MinDistance) {
        m_btnMeasure->setChecked(false);
        return;
    }

    if (!measureOn)
        m_btnMeasure->setChecked(true); // Creates m_widgetMeasure if needed

    if (m_widgetMeasure)
        m_widgetMeasure->setMeasureType(MeasureType::MinDistance);
}

void WidgetGuiDocument::exclusiveButtonCheck(const ButtonFlat* btnCheck)
{
    if (!btnCheck || !btnCheck->isChecked())
        return;

    ButtonFlat* arrayToggleBtn[] = { m_btnGrid, m_btnEditClipping, m_btnExplode, m_btnMeasure };
    for (ButtonFlat* btn : arrayToggleBtn) {
        assert(btn->isCheckable());
        if (btn != btnCheck)
            btn->setChecked(false);
    }
}

void WidgetGuiDocument::layoutWidgetPanel(QWidget* panel)
{
    QWidget* widget = panel ? panel->parentWidget() : nullptr;
    if (widget) {
        const QRect ctrlRect = this->viewControlsRect();
        const int margin = panel->devicePixelRatio() * Internal_widgetMargin;
        widget->move(ctrlRect.left(), ctrlRect.bottom() + margin);
    }
}

void WidgetGuiDocument::layoutWidgetPanels()
{
    QWidget* widgetPanels[] = {
        m_widgetGrid, m_widgetClipPlanes, m_widgetExplodeAsm, m_widgetMeasure
    };
    for (QWidget* panel : widgetPanels)
        this->layoutWidgetPanel(panel);
}

ButtonFlat* WidgetGuiDocument::createViewBtn(QWidget* parent, Theme::Icon icon, const QString& tooltip) const
{
    const QColor bkgndColor =
        m_qtOccView->supportsWidgetOpacity() ?
            Qt::transparent :
            mayoTheme()->color(Theme::Color::ButtonView3d_Background)
    ;

    auto btn = new ButtonFlat(parent);
    const double pxRatio = btn->devicePixelRatio();
    btn->setBackgroundBrush(bkgndColor);
    btn->setCheckedBrush(mayoTheme()->color(Theme::Color::ButtonView3d_Checked));
    btn->setHoverBrush(mayoTheme()->color(Theme::Color::ButtonView3d_Hover));
    btn->setIcon(mayoTheme()->icon(icon));
    btn->setIconSize(pxRatio * QSize{24, 24});
    btn->setFixedSize(pxRatio * QSize{40, 40});
    btn->setToolTip(tooltip);
    return btn;
}

QMenu* WidgetGuiDocument::createViewMenu(QWidget* parent) const
{
    static MenuIconSizeStyle* menuStyle = nullptr;
    if (!menuStyle) {
        menuStyle = new MenuIconSizeStyle;
        menuStyle->setMenuIconSize(m_btnFitAll->iconSize().width());
    }

    auto menu = new QMenu(parent);
    menu->setStyle(menuStyle);
    const QString strPanelBkgndColor = this->panelBackgroundColor().name(QColor::HexArgb);
    menu->setStyleSheet(QString("QMenu { background:%1; border: 0px }").arg(strPanelBkgndColor));
    menu->setWindowFlags(menu->windowFlags() | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    if (m_qtOccView->supportsWidgetOpacity())
        menu->setAttribute(Qt::WA_TranslucentBackground);

    return menu;
}

void WidgetGuiDocument::popupViewMenu(QMenu* menu, const ButtonFlat* menuBtn, const QWidget* container)
{
    menu->popup(menuBtn->mapToGlobal(QPoint{0, container->height()}));
}

void WidgetGuiDocument::createMenuViewProjections(QWidget* container)
{
    struct ButtonCreationData {
        V3d_TypeOfOrientation proj;
        Theme::Icon icon;
        QString text;
    };
    const ButtonCreationData btnCreationData[] = {
        { V3d_XposYnegZpos, Theme::Icon::View3dIso, tr("Isometric") },
        { V3d_Ypos, Theme::Icon::View3dBack,   tr("Back")},
        { V3d_Yneg, Theme::Icon::View3dFront,  tr("Front") },
        { V3d_Xneg, Theme::Icon::View3dLeft,   tr("Left") },
        { V3d_Xpos, Theme::Icon::View3dRight,  tr("Right") },
        { V3d_Zpos, Theme::Icon::View3dTop,    tr("Top") },
        { V3d_Zneg, Theme::Icon::View3dBottom, tr("Bottom") }
    };

    const QString strTemplateTooltip =
        tr("<b>Left-click</b>: popup menu of pre-defined views\n"
           "<b>CTRL+Left-click</b>: apply '%1' view");
    auto menuBtn = this->createViewBtn(container, Theme::Icon::View3dIso, QString{});
    container->layout()->addWidget(menuBtn);
    menuBtn->setToolTip(strTemplateTooltip.arg(btnCreationData[0].text));
    menuBtn->setData(static_cast<int>(btnCreationData[0].proj));
    auto menu = this->createViewMenu(menuBtn);

    for (const ButtonCreationData& btnData : btnCreationData) {
        auto action = menu->addAction(mayoTheme()->icon(btnData.icon), btnData.text);
        QObject::connect(action, &QAction::triggered, this, [=]{
            m_guiDoc->setViewCameraOrientation(btnData.proj, GuiDocument::ViewOrientationFlag_FitAll);
            menuBtn->setIcon(action->icon());
            menuBtn->setToolTip(strTemplateTooltip.arg(btnData.text));
            menuBtn->setData(int(btnData.proj));
            menuBtn->update();
        });
    }

    //QStyle::PE_IndicatorArrowDown
    QObject::connect(menuBtn, &ButtonFlat::clicked, this, [=]{
        if (!QGuiApplication::queryKeyboardModifiers().testFlag(Qt::ControlModifier)) {
            WidgetGuiDocument::popupViewMenu(menu, menuBtn, container);
        }
        else {
            auto orientation = V3d_TypeOfOrientation(menuBtn->data().toInt());
            m_guiDoc->setViewCameraOrientation(orientation, GuiDocument::ViewOrientationFlag_FitAll);
        }
    });
}

void WidgetGuiDocument::fitAll()
{
    this->fitAll(unsigned(GuiDocument::OnlySelectedGraphics | GuiDocument::OnlyVisibleGraphics));
}

void WidgetGuiDocument::fitAll(unsigned bndBoxFlags)
{
    m_guiDoc->runViewCameraAnimation([=](OccHandle<V3d_View> view) {
        GraphicsUtils::V3dView_fitAll(view, this->guiDocument()->graphicsBoundingBox(bndBoxFlags));
    });
}

void WidgetGuiDocument::toggleProjection()
{
    const OccHandle<Graphic3d_Camera>& camera = m_guiDoc->v3dView()->Camera();
    const bool isOrtho = camera->ProjectionType() == Graphic3d_Camera::Projection_Orthographic;
    camera->SetProjectionType(
        isOrtho ? Graphic3d_Camera::Projection_Perspective : Graphic3d_Camera::Projection_Orthographic
    );
    this->syncProjectionButton();
    m_guiDoc->graphicsView().redraw();
}

void WidgetGuiDocument::syncProjectionButton()
{
    const bool isOrtho =
        m_guiDoc->v3dView()->Camera()->ProjectionType() == Graphic3d_Camera::Projection_Orthographic;
    const Theme::Icon icon = isOrtho ? Theme::Icon::View3dProjectionOrtho : Theme::Icon::View3dProjectionPersp;
    const QString tooltip =
        isOrtho ?
            tr("Projection: orthographic\n<b>Click</b>: switch to perspective") :
            tr("Projection: perspective\n<b>Click</b>: switch to orthographic");
    if (m_btnProjection->toolTip() != tooltip) {
        m_btnProjection->setIcon(mayoTheme()->icon(icon));
        m_btnProjection->setToolTip(tooltip);
        m_btnProjection->update();
    }
}

void WidgetGuiDocument::handleSpaceMouseButton(Aspect_VKey key)
{
#if OCC_VERSION_HEX >= 0x070500
    auto fnSetViewOrientation = [=](V3d_TypeOfOrientation orientation) {
        m_guiDoc->setViewCameraOrientation(orientation, GuiDocument::ViewOrientationFlag_FitAll);
    };

    switch (key) {
    // "Fit" button of the 3D mouse always shows the whole model, whatever the current selection
    case Aspect_VKey_ViewFitAll:       return this->fitAll(unsigned(GuiDocument::OnlyVisibleGraphics));
    case Aspect_VKey_ViewTop:          return fnSetViewOrientation(V3d_Zpos);
    case Aspect_VKey_ViewBottom:       return fnSetViewOrientation(V3d_Zneg);
    case Aspect_VKey_ViewLeft:         return fnSetViewOrientation(V3d_Xneg);
    case Aspect_VKey_ViewRight:        return fnSetViewOrientation(V3d_Xpos);
    case Aspect_VKey_ViewFront:        return fnSetViewOrientation(V3d_Yneg);
    case Aspect_VKey_ViewBack:         return fnSetViewOrientation(V3d_Ypos);
    case Aspect_VKey_ViewAxoLeftProj:  return fnSetViewOrientation(V3d_XnegYnegZpos);
    case Aspect_VKey_ViewAxoRightProj: return fnSetViewOrientation(V3d_XposYnegZpos);
    default: break;
    }
#else
    // Aspect_VKey_View* keys are available since OpenCascade 7.5
    // SpaceMouse input is anyway disabled for OpenCascade < 7.5
    (void)key;
#endif
}

void WidgetGuiDocument::createMenuItemVisibility(QWidget* container)
{
    auto menuBtn = this->createViewBtn(container, Theme::Icon::VisibilityMenu, QString{});
    container->layout()->addWidget(menuBtn);
    menuBtn->setToolTip(tr("Show/hide items"));
    auto menu = this->createViewMenu(menuBtn);

    // Helper function to make addition of QMenu actions more straightforward
    auto fnAddAction = [=](Theme::Icon icon, const QString& text) {
        return menu->addAction(mayoTheme()->icon(icon), text);
    };
    // Create menu actions
    auto actionShowAll = fnAddAction(Theme::Icon::VisibilityShowAll, tr("Show all"));
    auto actionShowSel = fnAddAction(Theme::Icon::VisibilityShowSelection, tr("Show selection"));
    auto actionHideSel = fnAddAction(Theme::Icon::VisibilityHideSelection, tr("Hide selection"));
    auto actionShowSelOnly = fnAddAction(Theme::Icon::VisibilityShowSelectionOnly, tr("Show only selection"));

    QObject::connect(actionShowAll, &QAction::triggered, this, &WidgetGuiDocument::showAllItems);
    QObject::connect(actionShowSel, &QAction::triggered, this, [=]{ this->setSelectedItemsVisible(true); });
    QObject::connect(actionHideSel, &QAction::triggered, this, [=]{ this->setSelectedItemsVisible(false); });
    QObject::connect(actionShowSelOnly, &QAction::triggered, this, &WidgetGuiDocument::showSelectedItemsOnly);

    // Popup menu
    QObject::connect(menuBtn, &ButtonFlat::clicked, this, [=]{
        const bool allEntityVisible = this->allEntityNodesVisible();
        const auto vecSelectedNodeId = this->selectedDocumentNodeIds();
        const bool allSelectedItemVisible = std::all_of(
            vecSelectedNodeId.cbegin(), vecSelectedNodeId.cend(),
            [=](TreeNodeId nodeId) { return m_guiDoc->nodeVisibleState(nodeId) == CheckState::On; }
        );
        const bool allSelectedItemHidden = std::all_of(
            vecSelectedNodeId.cbegin(), vecSelectedNodeId.cend(),
            [=](TreeNodeId nodeId) { return m_guiDoc->nodeVisibleState(nodeId) == CheckState::Off; }
        );

        actionShowAll->setEnabled(!allEntityVisible);
        actionShowSel->setEnabled(!allSelectedItemVisible);
        actionHideSel->setEnabled(!allSelectedItemHidden);
        actionShowSelOnly->setEnabled(!vecSelectedNodeId.empty());
        WidgetGuiDocument::popupViewMenu(menu, menuBtn, container);
    });
}

std::vector<TreeNodeId> WidgetGuiDocument::selectedDocumentNodeIds() const
{
    std::vector<TreeNodeId> nodeIds;
    const GuiApplication* guiApp = m_guiDoc->guiApplication();
    for (const ApplicationItem& appItem : guiApp->selectionModel()->selectedItems()) {
        if (appItem.isDocumentTreeNode() && appItem.document() == m_guiDoc->document())
            nodeIds.push_back(appItem.documentTreeNode().id());
    }

    return nodeIds;
}

bool WidgetGuiDocument::allEntityNodesVisible() const
{
    const DocumentPtr doc = m_guiDoc->document();
    return std::all_of(
        doc->allEntityNodeIds().begin(), doc->allEntityNodeIds().end(),
        [=](TreeNodeId nodeId) { return m_guiDoc->nodeVisibleState(nodeId) == CheckState::On; }
    );
}

void WidgetGuiDocument::showAllItems()
{
    for (TreeNodeId nodeId : m_guiDoc->document()->allEntityNodeIds())
        m_guiDoc->setNodeVisible(nodeId, true);

    m_guiDoc->graphicsScene()->redraw();
}

void WidgetGuiDocument::setSelectedItemsVisible(bool on)
{
    for (TreeNodeId nodeId : this->selectedDocumentNodeIds())
        m_guiDoc->setNodeVisible(nodeId, on);

    m_guiDoc->graphicsScene()->redraw();
}

void WidgetGuiDocument::showSelectedItemsOnly()
{
    // Hide all entities(root nodes)
    for (TreeNodeId nodeId : m_guiDoc->document()->allEntityNodeIds())
        m_guiDoc->setNodeVisible(nodeId, false);

    // Show selected document nodes
    for (TreeNodeId nodeId : this->selectedDocumentNodeIds())
        m_guiDoc->setNodeVisible(nodeId, true);

    m_guiDoc->graphicsScene()->redraw();
}

void WidgetGuiDocument::setContextMenuOptions(const ContextMenuOptions& options)
{
    m_contextMenuOptions = options;
}

void WidgetGuiDocument::popupContextMenu(const QPoint& globalPos)
{
    const ContextMenuOptions& opts = m_contextMenuOptions;
    if (!opts.hideSelection && !opts.showSelectionOnly && !opts.showAll
            && !opts.fitSelection && !opts.clearSelection)
    {
        return;
    }

    GraphicsScene* gfxScene = m_guiDoc->graphicsScene();
    // Right-click on a highlighted item while nothing is selected: select that item first
    const bool measureOn = m_widgetMeasure && m_btnMeasure->isChecked();
    if (!measureOn && gfxScene->selectedCount() == 0 && gfxScene->currentHighlightedOwner()) {
        gfxScene->select();
        m_qtOccView->redraw();
    }

    const std::vector<TreeNodeId> vecSelectedNodeId = this->selectedDocumentNodeIds();
    const bool hasSelection = !vecSelectedNodeId.empty();

    auto menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    auto fnAddAction = [=](Theme::Icon icon, const QString& text, bool enabled, auto fnTriggered) {
        QAction* action = menu->addAction(mayoTheme()->icon(icon), text);
        action->setEnabled(enabled);
        QObject::connect(action, &QAction::triggered, this, fnTriggered);
    };

    if (opts.hideSelection) {
        fnAddAction(Theme::Icon::VisibilityHideSelection, tr("Hide"), hasSelection, [=]{
            this->setSelectedItemsVisible(false);
            gfxScene->clearSelection();
            m_qtOccView->redraw();
        });
    }

    if (opts.showSelectionOnly) {
        fnAddAction(Theme::Icon::VisibilityShowSelectionOnly, tr("Show only selection"), hasSelection, [=]{
            this->showSelectedItemsOnly();
        });
    }

    if (opts.showAll) {
        fnAddAction(Theme::Icon::VisibilityShowAll, tr("Show all"), !this->allEntityNodesVisible(), [=]{
            this->showAllItems();
        });
    }

    if (opts.fitSelection) {
        if (!menu->isEmpty())
            menu->addSeparator();

        fnAddAction(Theme::Icon::Expand, tr("Fit selection"), hasSelection, [=]{ this->fitAll(); });
    }

    if (opts.clearSelection) {
        fnAddAction(Theme::Icon::Cross, tr("Clear selection"), gfxScene->selectedCount() > 0, [=]{
            gfxScene->clearSelection();
            m_qtOccView->redraw();
        });
    }

    // Defer popup: mouse release event is still being processed by the 3D view
    QTimer::singleShot(0, menu, [=]{ menu->popup(globalPos); });
}

QRect WidgetGuiDocument::viewControlsRect() const
{
    return m_widgetBtns->frameGeometry();
}

void WidgetGuiDocument::layoutViewControls()
{
    const int margin = this->devicePixelRatio() * 2 * Internal_widgetMargin;
    auto fnGetViewControlsPos = [=]() -> QPoint {
        if (m_guiDoc->viewTrihedronMode() == GuiDocument::ViewTrihedronMode::AisViewCube) {
            const int viewCubeBndSize = m_guiDoc->aisViewCubeBoundingSize() / m_guiDoc->devicePixelRatio();
            if (m_guiDoc->viewTrihedronCorner() == Aspect_TOTP_LEFT_UPPER)
                return { margin, viewCubeBndSize + margin };
        }

        return { margin, margin };
    };

    m_widgetBtns->move(fnGetViewControlsPos());
}

} // namespace Mayo
