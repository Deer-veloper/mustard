/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include "../base/document.h"
#include "theme.h"
#include "widget_occ_view_controller.h"

#include <QtWidgets/QWidget>
#include <V3d_TypeOfOrientation.hxx>

class QMenu;

namespace Mayo {

class ButtonFlat;
class GuiDocument;
class IWidgetOccView;
class WidgetClipPlanes;
class WidgetExplodeAssembly;
class WidgetGrid;
class WidgetMeasure;

// QWidget providing user-interaction with a GuiDocument object
class WidgetGuiDocument : public QWidget {
    Q_OBJECT
public:
    WidgetGuiDocument(GuiDocument* guiDoc, QWidget* parent = nullptr);
    ~WidgetGuiDocument();

    GuiDocument* guiDocument() const { return m_guiDoc; }
    WidgetOccViewController* controller() const { return m_controller; }
    IWidgetOccView* view() const { return m_qtOccView; }

    Document::Identifier documentIdentifier() const;

    QColor panelBackgroundColor() const;

    // Items of the context menu popped up on right-click in the 3D view
    struct ContextMenuOptions {
        bool hideSelection = true;
        bool showSelectionOnly = true;
        bool showAll = true;
        bool fitSelection = true;
        bool clearSelection = true;
    };
    const ContextMenuOptions& contextMenuOptions() const { return m_contextMenuOptions; }
    void setContextMenuOptions(const ContextMenuOptions& options);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    QWidget* createWidgetPanelContainer(QWidget* widgetContents);
    void updageWidgetPanelControls(QWidget* panelWidget, ButtonFlat* btnPanel);

    void toggleWidgetGrid(bool on);
    void toggleWidgetClipPlanes(bool on);
    void toggleWidgetExplode(bool on);
    void toggleWidgetMeasure(bool on);
    void toggleMeasureMinDistance();
    void exclusiveButtonCheck(const ButtonFlat* btn);

    void fitAll();
    void fitAll(unsigned bndBoxFlags); // GuiDocument::GraphicsBoundingBoxFlags
    void toggleProjection();
    void syncProjectionButton();
    void handleSpaceMouseButton(Aspect_VKey key);

    void createMenuViewProjections(QWidget* container);
    void createMenuItemVisibility(QWidget* container);

    std::vector<TreeNodeId> selectedDocumentNodeIds() const;
    bool allEntityNodesVisible() const;
    void showAllItems();
    void setSelectedItemsVisible(bool on);
    void showSelectedItemsOnly();
    void popupContextMenu(const QPoint& globalPos);
    QRect viewControlsRect() const;
    void layoutViewControls();
    void layoutWidgetPanel(QWidget* panel);
    void layoutWidgetPanels();

    ButtonFlat* createViewBtn(QWidget* parent, Theme::Icon icon, const QString& tooltip) const;
    QMenu* createViewMenu(QWidget* parent) const;
    static void popupViewMenu(QMenu* menu, const ButtonFlat* btnMenu, const QWidget* container);

    GuiDocument* m_guiDoc = nullptr;
    IWidgetOccView* m_qtOccView = nullptr;
    QWidget* m_widgetBtns = nullptr;
    WidgetOccViewController* m_controller = nullptr;
    WidgetClipPlanes* m_widgetClipPlanes = nullptr;
    WidgetExplodeAssembly* m_widgetExplodeAsm = nullptr;
    WidgetGrid* m_widgetGrid = nullptr;
    WidgetMeasure* m_widgetMeasure = nullptr;
    QRect m_rectControls;
    ContextMenuOptions m_contextMenuOptions;

    ButtonFlat* m_btnFitAll = nullptr;
    ButtonFlat* m_btnGrid = nullptr;
    ButtonFlat* m_btnEditClipping = nullptr;
    ButtonFlat* m_btnExplode = nullptr;
    ButtonFlat* m_btnMeasure = nullptr;
    ButtonFlat* m_btnProjection = nullptr;
};

} // namespace Mayo
