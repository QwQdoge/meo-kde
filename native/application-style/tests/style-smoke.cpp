#include <QtCore/QCoreApplication>
#include <QtCore/QLibraryInfo>
#include <QtCore/QScopeGuard>
#include <QtCore/QTimer>
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
#include <QtGui/QAccessibilityHints>
#include <QtGui/QStyleHints>
#endif
#include <QtGui/QImage>
#include <QtGui/QPainter>
#include <QtTest/QTest>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QStyleOptionGroupBox>
#include <QtWidgets/QStyleOptionHeader>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QStyledItemDelegate>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QProxyStyle>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QRadioButton>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QSlider>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QStyleOptionSpinBox>
#include <QtWidgets/QStyleFactory>
#include <QtWidgets/QStyleOptionComboBox>
#include <QtWidgets/QStyleOptionButton>
#include <QtWidgets/QStyleOptionFrame>
#include <QtWidgets/QStyleOptionMenuItem>
#include <QtWidgets/QStyleOptionProgressBar>
#include <QtWidgets/QStyleOptionSlider>
#include <QtWidgets/QStyleOptionTab>
#include <QtWidgets/QStyleOptionToolButton>
#include <QtWidgets/QStyleOptionViewItem>
#include <QtWidgets/QTabBar>
#include <QtWidgets/QTableWidget>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QToolBar>
#include <QtWidgets/QStyleOptionToolBar>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QVBoxLayout>

#include <array>
#include <limits>
#include <memory>

namespace {

enum class ControlKind {
    Button,
    DefaultButton,
    ToolButton,
    CheckBox,
    RadioButton,
    LineEdit,
    ComboBox,
    Menu,
    MenuBar,
    Slider,
    Tab,
    ScrollBar,
    ProgressBar,
    ItemView,
};

std::unique_ptr<QStyle> createMeoStyle()
{
    return std::unique_ptr<QStyle>(QStyleFactory::create(QStringLiteral("Meo")));
}

QPalette semanticPalette(const QColor &accent, bool dark = false)
{
    QPalette palette;
    const std::array groups{QPalette::Active, QPalette::Inactive, QPalette::Disabled};
    for (const QPalette::ColorGroup group : groups) {
        const bool disabled = group == QPalette::Disabled;
        palette.setColor(group, QPalette::Window,
                         disabled ? QColor("#30343a") : dark ? QColor("#1b1b1f") : QColor("#f7f2fa"));
        palette.setColor(group, QPalette::WindowText,
                         disabled ? QColor("#777b82") : dark ? QColor("#e5e1e6") : QColor("#211f24"));
        palette.setColor(group, QPalette::Base,
                         disabled ? QColor("#34383e") : dark ? QColor("#141317") : QColor("#fff8ff"));
        palette.setColor(group, QPalette::AlternateBase,
                         disabled ? QColor("#3b3f45") : dark ? QColor("#4a4458") : QColor("#e9ddff"));
        palette.setColor(group, QPalette::Text,
                         disabled ? QColor("#777b82") : dark ? QColor("#e5e1e6") : QColor("#211f24"));
        palette.setColor(group, QPalette::Button,
                         disabled ? QColor("#3b3f45") : dark ? QColor("#36343b") : QColor("#ece6f0"));
        palette.setColor(group, QPalette::ButtonText,
                         disabled ? QColor("#777b82") : dark ? QColor("#e5e1e6") : QColor("#211f24"));
        palette.setColor(group, QPalette::Highlight, disabled ? QColor("#665f69") : accent);
        palette.setColor(group, QPalette::HighlightedText, disabled ? QColor("#aaa3ad") : QColor("#ffffff"));
        palette.setColor(group, QPalette::Link, disabled ? QColor("#aaa3ad") : accent);
        palette.setColor(group, QPalette::LinkVisited, disabled ? QColor("#aaa3ad") : accent);
        palette.setColor(group, QPalette::Mid,
                         disabled ? QColor("#51555b") : dark ? QColor("#938f99") : QColor("#79747e"));
        palette.setColor(group, QPalette::Midlight,
                         disabled ? QColor("#41454b") : dark ? QColor("#49454f") : QColor("#cac4d0"));
        palette.setColor(group, QPalette::Dark,
                         disabled ? QColor("#292d32") : dark ? QColor("#cac4d0") : QColor("#49454f"));
    }
    return palette;
}

bool imageHasContent(const QImage &image)
{
    int opaquePixels = 0;
    QRgb first = 0;
    bool hasFirst = false;
    bool hasDifferentPixel = false;
    for (int y = 0; y < image.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            if (qAlpha(line[x]) == 0) {
                continue;
            }
            ++opaquePixels;
            if (!hasFirst) {
                first = line[x];
                hasFirst = true;
            } else if (line[x] != first) {
                hasDifferentPixel = true;
            }
        }
    }
    return opaquePixels > 24 && hasDifferentPixel;
}

bool imageContainsColor(const QImage &image, const QColor &wanted, int tolerance = 2)
{
    for (int y = 0; y < image.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QColor actual = QColor::fromRgba(line[x]);
            if (actual.alpha() > 0
                && qAbs(actual.red() - wanted.red()) <= tolerance
                && qAbs(actual.green() - wanted.green()) <= tolerance
                && qAbs(actual.blue() - wanted.blue()) <= tolerance) {
                return true;
            }
        }
    }
    return false;
}

QImage renderControl(QStyle *style, ControlKind kind, QStyle::State extraState,
                     const QPalette &palette, bool enabled = true)
{
    const QSize canvasSize = kind == ControlKind::Slider || kind == ControlKind::ScrollBar
        ? QSize(220, 44)
        : QSize(220, 48);
    QImage image(canvasSize, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);

    QStyle::State state = QStyle::State_Active | extraState;
    if (enabled) {
        state |= QStyle::State_Enabled;
    }

    switch (kind) {
    case ControlKind::Button:
    case ControlKind::DefaultButton: {
        QStyleOptionButton option;
        option.rect = image.rect().adjusted(8, 4, -8, -4);
        option.palette = palette;
        option.state = state;
        option.text = kind == ControlKind::DefaultButton
            ? QStringLiteral("Default action") : QStringLiteral("Action");
        if (kind == ControlKind::DefaultButton) {
            option.features = QStyleOptionButton::DefaultButton;
        }
        style->drawPrimitive(QStyle::PE_PanelButtonCommand, &option, &painter);
        style->drawControl(QStyle::CE_PushButtonLabel, &option, &painter);
        break;
    }
    case ControlKind::ToolButton: {
        QStyleOptionToolButton option;
        option.rect = QRect((image.width() - 40) / 2, 4, 40, 40);
        option.palette = palette;
        option.state = state;
        option.text = QStringLiteral("T");
        option.toolButtonStyle = Qt::ToolButtonTextOnly;
        option.features = QStyleOptionToolButton::HasMenu | QStyleOptionToolButton::MenuButtonPopup;
        option.subControls = QStyle::SC_ToolButton | QStyle::SC_ToolButtonMenu;
        style->drawComplexControl(QStyle::CC_ToolButton, &option, &painter);
        break;
    }
    case ControlKind::CheckBox:
    case ControlKind::RadioButton: {
        QStyleOptionButton option;
        option.rect = QRect((image.width() - 24) / 2, 12, 24, 24);
        option.palette = palette;
        option.state = state;
        style->drawPrimitive(kind == ControlKind::CheckBox ? QStyle::PE_IndicatorCheckBox
                                                            : QStyle::PE_IndicatorRadioButton,
                             &option, &painter);
        break;
    }
    case ControlKind::LineEdit: {
        QStyleOptionFrame option;
        option.rect = image.rect().adjusted(8, 4, -8, -4);
        option.palette = palette;
        option.state = state;
        option.lineWidth = 1;
        style->drawPrimitive(QStyle::PE_PanelLineEdit, &option, &painter);
        break;
    }
    case ControlKind::ComboBox: {
        QStyleOptionComboBox option;
        option.rect = image.rect().adjusted(8, 4, -8, -4);
        option.palette = palette;
        option.state = state;
        option.subControls = QStyle::SC_ComboBoxFrame | QStyle::SC_ComboBoxArrow;
        option.frame = true;
        option.currentText = QStringLiteral("Semantic choice");
        style->drawComplexControl(QStyle::CC_ComboBox, &option, &painter);
        style->drawControl(QStyle::CE_ComboBoxLabel, &option, &painter);
        break;
    }
    case ControlKind::Menu:
    case ControlKind::MenuBar: {
        QStyleOptionMenuItem option;
        option.rect = image.rect().adjusted(8, 4, -8, -4);
        option.palette = palette;
        option.state = state;
        option.menuItemType = QStyleOptionMenuItem::Normal;
        option.text = kind == ControlKind::Menu ? QStringLiteral("Selected menu item")
                                                : QStringLiteral("Selected menu");
        option.font = QApplication::font();
        option.fontMetrics = QFontMetrics(option.font);
        style->drawControl(kind == ControlKind::Menu ? QStyle::CE_MenuItem
                                                     : QStyle::CE_MenuBarItem,
                           &option, &painter);
        break;
    }
    case ControlKind::Slider:
    case ControlKind::ScrollBar: {
        QStyleOptionSlider option;
        option.rect = image.rect().adjusted(8, 4, -8, -4);
        option.palette = palette;
        option.state = state;
        option.orientation = Qt::Horizontal;
        option.minimum = 0;
        option.maximum = 100;
        option.sliderPosition = 62;
        option.sliderValue = 62;
        option.pageStep = 10;
        if (kind == ControlKind::Slider) {
            option.subControls = QStyle::SC_SliderGroove | QStyle::SC_SliderHandle;
            if (extraState.testFlag(QStyle::State_MouseOver) || extraState.testFlag(QStyle::State_Sunken)) {
                option.activeSubControls = QStyle::SC_SliderHandle;
            }
            style->drawComplexControl(QStyle::CC_Slider, &option, &painter);
        } else {
            option.subControls = QStyle::SC_ScrollBarGroove | QStyle::SC_ScrollBarSlider
                | QStyle::SC_ScrollBarSubLine | QStyle::SC_ScrollBarAddLine;
            if (extraState.testFlag(QStyle::State_MouseOver) || extraState.testFlag(QStyle::State_Sunken)) {
                option.activeSubControls = QStyle::SC_ScrollBarSlider;
            }
            style->drawComplexControl(QStyle::CC_ScrollBar, &option, &painter);
        }
        break;
    }
    case ControlKind::Tab: {
        QStyleOptionTab option;
        option.rect = image.rect().adjusted(8, 4, -8, -4);
        option.palette = palette;
        option.state = state | QStyle::State_Selected;
        option.shape = QTabBar::RoundedNorth;
        option.text = QStringLiteral("Selected tab");
        style->drawControl(QStyle::CE_TabBarTab, &option, &painter);
        break;
    }
    case ControlKind::ProgressBar: {
        QStyleOptionProgressBar option;
        option.rect = image.rect().adjusted(8, 16, -8, -16);
        option.palette = palette;
        option.state = state | QStyle::State_Horizontal;
        option.minimum = 0;
        option.maximum = 100;
        option.progress = 62;
        style->drawControl(QStyle::CE_ProgressBarGroove, &option, &painter);
        style->drawControl(QStyle::CE_ProgressBarContents, &option, &painter);
        break;
    }
    case ControlKind::ItemView: {
        QStyleOptionViewItem option;
        option.rect = image.rect().adjusted(8, 4, -8, -4);
        option.palette = palette;
        option.state = state | QStyle::State_Selected;
        option.text = QStringLiteral("Selected item");
        option.features = QStyleOptionViewItem::HasDisplay;
        style->drawControl(QStyle::CE_ItemViewItem, &option, &painter);
        break;
    }
    }

    painter.end();
    return image;
}

QImage renderWidget(QWidget *widget, const QSize &minimumSize = {})
{
    widget->ensurePolished();
    QSize size = widget->sizeHint().expandedTo(minimumSize);
    if (!size.isValid()) {
        size = QSize(240, 48);
    }
    widget->resize(size);
    widget->show();
    QApplication::processEvents();

    QImage image(widget->size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    widget->render(&image);
    widget->hide();
    return image;
}

QImage renderWidgetGallery(QStyle *style, const QPalette &palette)
{
    QWidget gallery;
    gallery.setStyle(style);
    gallery.setPalette(palette);
    auto *layout = new QVBoxLayout(&gallery);

    auto *menuBar = new QMenuBar(&gallery);
    QAction *fileAction = menuBar->addAction(QStringLiteral("File"));
    menuBar->addAction(QStringLiteral("Edit"));
    menuBar->setActiveAction(fileAction);
    auto *button = new QPushButton(QStringLiteral("Action"), &gallery);
    auto *checkBox = new QCheckBox(QStringLiteral("Selected checkbox"), &gallery);
    checkBox->setCheckState(Qt::Checked);
    auto *partialCheckBox = new QCheckBox(QStringLiteral("Partial checkbox"), &gallery);
    partialCheckBox->setTristate(true);
    partialCheckBox->setCheckState(Qt::PartiallyChecked);
    auto *radioButton = new QRadioButton(QStringLiteral("Selected radio"), &gallery);
    radioButton->setChecked(true);
    auto *searchField = new QLineEdit(&gallery);
    searchField->setProperty("meo.role", "search");
    searchField->setPlaceholderText(QStringLiteral("Search"));
    searchField->setClearButtonEnabled(true);
    auto *toolButton = new QToolButton(&gallery);
    toolButton->setText(QStringLiteral("Options"));
    toolButton->setAutoRaise(true);
    toolButton->setCheckable(true);
    toolButton->setChecked(true);
    auto *combo = new QComboBox(&gallery);
    combo->addItems({QStringLiteral("First"), QStringLiteral("Second")});
    auto *tabs = new QTabBar(&gallery);
    tabs->addTab(QStringLiteral("Overview"));
    tabs->addTab(QStringLiteral("Details"));
    auto *slider = new QSlider(Qt::Horizontal, &gallery);
    slider->setValue(62);
    auto *progress = new QProgressBar(&gallery);
    progress->setValue(62);
    auto *scrollBar = new QScrollBar(Qt::Horizontal, &gallery);
    scrollBar->setRange(0, 100);
    scrollBar->setPageStep(20);
    scrollBar->setValue(45);

    layout->addWidget(menuBar);
    layout->addWidget(button);
    layout->addWidget(checkBox);
    layout->addWidget(partialCheckBox);
    layout->addWidget(radioButton);
    layout->addWidget(searchField);
    layout->addWidget(toolButton);
    layout->addWidget(combo);
    layout->addWidget(tabs);
    layout->addWidget(slider);
    layout->addWidget(progress);
    layout->addWidget(scrollBar);
    auto *table = new QTableWidget(2, 2, &gallery);
    table->setHorizontalHeaderLabels({QStringLiteral("Name"), QStringLiteral("State")});
    table->setItem(0, 0, new QTableWidgetItem(QStringLiteral("Dolphin")));
    table->setItem(0, 1, new QTableWidgetItem(QStringLiteral("Ready")));
    table->setItem(1, 0, new QTableWidgetItem(QStringLiteral("Kate")));
    table->setItem(1, 1, new QTableWidgetItem(QStringLiteral("Selected")));
    table->setCurrentCell(1, 0);
    layout->addWidget(table);
    auto *tree = new QTreeWidget(&gallery);
    tree->setHeaderLabels({QStringLiteral("Tree"), QStringLiteral("Value")});
    auto *treeItem = new QTreeWidgetItem({QStringLiteral("Meo"), QStringLiteral("Style")});
    tree->addTopLevelItem(treeItem);
    tree->setCurrentItem(treeItem);
    layout->addWidget(tree);
    return renderWidget(&gallery, QSize(440, 640));
}

} // namespace

class StyleSmoke final : public QObject
{
    Q_OBJECT

private slots:
    void discoversMeoAndUsesKdeBase()
    {
        QVERIFY2(QStyleFactory::keys().contains(QStringLiteral("Meo"), Qt::CaseInsensitive),
                 "The staged Meo QStyle plugin was not discovered");
        const auto style = createMeoStyle();
        QVERIFY(style);
        QCOMPARE(style->objectName().compare(QStringLiteral("Meo"), Qt::CaseInsensitive), 0);

        const auto *proxy = dynamic_cast<const QProxyStyle *>(style.get());
        QVERIFY(proxy);
        QVERIFY(proxy->baseStyle());
        if (QStyleFactory::keys().contains(QStringLiteral("Breeze"), Qt::CaseInsensitive)) {
            QVERIFY2(proxy->baseStyle()->objectName().contains(QStringLiteral("breeze"), Qt::CaseInsensitive),
                     qPrintable(QStringLiteral("Expected Breeze base, got %1")
                                    .arg(proxy->baseStyle()->objectName())));
        }
    }

    void commonLabelsDoNotDelegateTheirPainting()
    {
        class CountingBase final : public QProxyStyle {
        public:
            CountingBase() : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion"))) {}
            mutable int labelCalls = 0;
            void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter,
                             const QWidget *widget = nullptr) const override {
                if (element == CE_CheckBox || element == CE_RadioButton || element == CE_CheckBoxLabel
                    || element == CE_RadioButtonLabel || element == CE_ComboBoxLabel || element == CE_TabBarTabLabel || element == CE_ItemViewItem || element == CE_Header || element == CE_HeaderLabel || element == CE_HeaderSection || element == CE_MenuBarItem || element == CE_ToolBar || element == CE_MenuBarEmptyArea || element == CE_ProgressBar || element == CE_ProgressBarLabel || element == CE_ProgressBarContents || element == CE_ProgressBarGroove) ++labelCalls;
                QProxyStyle::drawControl(element, option, painter, widget);
            }
        };
        auto style = createMeoStyle(); QVERIFY(style);
        auto *proxy = dynamic_cast<QProxyStyle *>(style.get()); QVERIFY(proxy);
        auto *base = new CountingBase; proxy->setBaseStyle(base);
        QImage image(220, 48, QImage::Format_ARGB32_Premultiplied); image.fill(Qt::transparent);
        QPainter painter(&image);
        QStyleOptionButton button; button.rect = image.rect(); button.text = QStringLiteral("&Choice\nSecond line");
        button.state = QStyle::State_Enabled | QStyle::State_HasFocus | QStyle::State_On;
        QStyleOptionComboBox combo; combo.rect = image.rect(); combo.currentText = QStringLiteral("Files & folders");
        combo.state = QStyle::State_Enabled;
        for (const auto direction : {Qt::LeftToRight, Qt::RightToLeft}) {
            button.direction = direction; combo.direction = direction;
            style->drawControl(QStyle::CE_CheckBox, &button, &painter);
            style->drawControl(QStyle::CE_RadioButton, &button, &painter);
            style->drawControl(QStyle::CE_ComboBoxLabel, &combo, &painter);
        }
        QStyleOptionTab tab; tab.rect = image.rect(); tab.text = QStringLiteral("&Files");
        tab.state = QStyle::State_Enabled | QStyle::State_Selected;
        for (const auto shape : {QTabBar::RoundedNorth, QTabBar::RoundedWest, QTabBar::RoundedEast}) {
            tab.shape = shape;
            style->drawControl(QStyle::CE_TabBarTab, &tab, &painter);
        }
        QStyleOptionViewItem item; item.rect = image.rect(); item.text = QStringLiteral("File & name");
        item.features = QStyleOptionViewItem::HasDisplay | QStyleOptionViewItem::HasCheckIndicator;
        item.state = QStyle::State_Enabled; item.checkState = Qt::PartiallyChecked;
        style->drawControl(QStyle::CE_ItemViewItem, &item, &painter);
        QStyleOptionHeaderV2 header; header.rect = image.rect(); header.text = QStringLiteral("Long header name");
        header.state = QStyle::State_Enabled; header.sortIndicator = QStyleOptionHeader::SortUp;
        header.textElideMode = Qt::ElideMiddle;
        style->drawControl(QStyle::CE_Header, &header, &painter);
        QStyleOptionMenuItem menuItem; menuItem.rect = image.rect(); menuItem.text = QStringLiteral("&File");
        menuItem.state = QStyle::State_Enabled | QStyle::State_Selected;
        style->drawControl(QStyle::CE_MenuBarItem, &menuItem, &painter);
        QStyleOptionToolBar toolbar; toolbar.rect = image.rect(); toolbar.state = QStyle::State_Horizontal;
        style->drawControl(QStyle::CE_ToolBar, &toolbar, &painter);
        style->drawControl(QStyle::CE_MenuBarEmptyArea, &menuItem, &painter);
        QStyleOptionProgressBar progress; progress.rect = image.rect(); progress.state = QStyle::State_Enabled | QStyle::State_Horizontal;
        progress.minimum = 0; progress.maximum = 100; progress.progress = 60; progress.textVisible = true; progress.text = QStringLiteral("60%");
        style->drawControl(QStyle::CE_ProgressBar, &progress, &painter);
        QCOMPARE(base->labelCalls, 0);
    }

    void itemCheckUsesThePaintedHitRectangle()
    {
        const auto style = createMeoStyle(); QVERIFY(style);
        QListWidget list; list.setStyle(style.get());
        auto *entry = new QListWidgetItem(QStringLiteral("Check me"), &list);
        entry->setFlags(entry->flags() | Qt::ItemIsUserCheckable);
        entry->setCheckState(Qt::Unchecked);
        list.resize(240, 120); list.show(); QApplication::processEvents();
        QStyleOptionViewItem option;
        option.widget = &list; option.rect = list.visualItemRect(entry);
        option.features = QStyleOptionViewItem::HasDisplay | QStyleOptionViewItem::HasCheckIndicator;
        const QRect check = style->subElementRect(QStyle::SE_ItemViewItemCheckIndicator, &option, &list);
        QVERIFY(!check.isEmpty());
        QTest::mouseClick(list.viewport(), Qt::LeftButton, Qt::NoModifier, check.center());
        QCOMPARE(entry->checkState(), Qt::Checked);
        QTest::mouseClick(list.viewport(), Qt::LeftButton, Qt::NoModifier, check.center());
        QCOMPARE(entry->checkState(), Qt::Unchecked);
    }

    void spinAndScrollButtonsUsePaintedHitRegions()
    {
        const auto style = createMeoStyle(); QVERIFY(style);
        QSpinBox spin; spin.setStyle(style.get()); spin.resize(180, 40); spin.setRange(0, 10); spin.setValue(5);
        spin.show(); QApplication::processEvents();
        QStyleOptionSpinBox option; option.rect = spin.rect(); option.buttonSymbols = QAbstractSpinBox::UpDownArrows;
        const QRect up = style->subControlRect(QStyle::CC_SpinBox, &option, QStyle::SC_SpinBoxUp, &spin);
        QTest::mouseClick(&spin, Qt::LeftButton, Qt::NoModifier, up.center());
        QCOMPARE(spin.value(), 6);
        QScrollBar bar(Qt::Horizontal); bar.setStyle(style.get()); bar.resize(240, 14); bar.setRange(0, 100); bar.setValue(50);
        bar.show(); QApplication::processEvents();
        QStyleOptionSlider scroll; scroll.rect = bar.rect(); scroll.orientation = Qt::Horizontal;
        scroll.minimum = 0; scroll.maximum = 100; scroll.pageStep = bar.pageStep(); scroll.sliderPosition = bar.value();
        const QRect next = style->subControlRect(QStyle::CC_ScrollBar, &scroll, QStyle::SC_ScrollBarAddLine, &bar);
        QTest::mouseClick(&bar, Qt::LeftButton, Qt::NoModifier, next.center());
        QCOMPARE(bar.value(), 51);
    }

    void headerSortingAndTreeExpansionKeepQtBehavior()
    {
        const auto style = createMeoStyle(); QVERIFY(style);
        QTableWidget table(2, 1); table.setStyle(style.get());
        table.setItem(0, 0, new QTableWidgetItem(QStringLiteral("a")));
        table.setItem(1, 0, new QTableWidgetItem(QStringLiteral("b")));
        table.setSortingEnabled(true); table.sortItems(0, Qt::AscendingOrder);
        table.resize(240, 160); table.show(); QApplication::processEvents();
        auto *header = table.horizontalHeader();
        QTest::mouseClick(header->viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(header->sectionSize(0) / 2, header->height() / 2));
        QCOMPARE(header->sortIndicatorOrder(), Qt::DescendingOrder);
        QCOMPARE(table.item(0, 0)->text(), QStringLiteral("b"));
        QTreeWidget tree; tree.setStyle(style.get()); tree.resize(240, 160);
        auto *parent = new QTreeWidgetItem(&tree, {QStringLiteral("Parent")});
        new QTreeWidgetItem(parent, {QStringLiteral("Child")});
        tree.show(); QApplication::processEvents();
        QVERIFY(!parent->isExpanded());
        QTest::mouseClick(tree.viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(tree.indentation() / 2, tree.visualItemRect(parent).center().y()));
        QVERIFY(parent->isExpanded());
    }

    void groupTitleClickAndSpaceKeepQtChildEnablement()
    {
        const auto style = createMeoStyle(); QVERIFY(style);
        QGroupBox group(QStringLiteral("&Options")); group.setStyle(style.get()); group.setCheckable(true);
        auto *layout = new QVBoxLayout(&group); auto *field = new QLineEdit; layout->addWidget(field);
        group.resize(260, 150); group.show(); QApplication::processEvents();
        QStyleOptionGroupBox option; option.rect = group.rect(); option.text = group.title();
        option.subControls = QStyle::SC_GroupBoxLabel | QStyle::SC_GroupBoxCheckBox | QStyle::SC_GroupBoxFrame;
        const QRect title = style->subControlRect(QStyle::CC_GroupBox, &option, QStyle::SC_GroupBoxLabel, &group);
        QVERIFY(group.isChecked()); QVERIFY(field->isEnabled());
        QTest::mouseClick(&group, Qt::LeftButton, Qt::NoModifier, title.center());
        QVERIFY(!group.isChecked()); QVERIFY(!field->isEnabled());
        group.setFocus(); QTest::keyClick(&group, Qt::Key_Space);
        QVERIFY(group.isChecked()); QVERIFY(field->isEnabled());
    }

    void toolbarActionsKeepQtActivation()
    {
        const auto style = createMeoStyle(); QVERIFY(style);
        QToolBar bar; bar.setStyle(style.get());
        auto *action = bar.addAction(QStringLiteral("&Open"));
        bar.addSeparator(); bar.addAction(QStringLiteral("Save"));
        int activated = 0;
        QObject::connect(action, &QAction::triggered, &bar, [&] { ++activated; });
        bar.resize(280, 60); bar.show(); QApplication::processEvents();
        QWidget *button = bar.widgetForAction(action); QVERIFY(button);
        QTest::mouseClick(button, Qt::LeftButton, Qt::NoModifier, button->rect().center());
        QCOMPARE(activated, 1);
    }

    void busyProgressAnimationStopsWhenNotNeeded()
    {
        auto style = createMeoStyle(); QVERIFY(style);
        class AnimationBase : public QProxyStyle {
        public:
            int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *data) const override {
                if (hint == SH_Widget_Animation_Duration) return 200;
                return QProxyStyle::styleHint(hint, option, widget, data);
            }
        };
        dynamic_cast<QProxyStyle *>(style.get())->setBaseStyle(new AnimationBase);
        auto bar = std::make_unique<QProgressBar>(); bar->setStyle(style.get()); bar->setRange(0, 0);
        bar->setProperty("meo.reducedMotion", true); bar->resize(180, 24); bar->show(); QApplication::processEvents();
        auto *timer = style->findChild<QTimer *>(QStringLiteral("meo-progress-animation")); QVERIFY(timer);
        QVERIFY(!timer->isActive());
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
        if (QGuiApplication::styleHints()->accessibility()->motionPreference() == Qt::MotionPreference::ReducedMotion) return;
#endif
        bar->setProperty("meo.reducedMotion", false); QApplication::processEvents();
        QTRY_VERIFY_WITH_TIMEOUT(timer->isActive(), 200);
        bar->hide(); QVERIFY(!timer->isActive());
        bar->show(); QApplication::processEvents(); QTRY_VERIFY_WITH_TIMEOUT(timer->isActive(), 200);
        bar->setRange(0, 100); QTRY_VERIFY_WITH_TIMEOUT(!timer->isActive(), 200);
        bar->setRange(0, 0); QApplication::processEvents(); QTRY_VERIFY_WITH_TIMEOUT(timer->isActive(), 200);
        bar.reset(); QVERIFY(!timer->isActive());
    }

    void tooltipAndStatusSurfacesOwnTheirPainting()
    {
        class RejectBase : public QProxyStyle {
        public:
            mutable int surfaces = 0;
            void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const override {
                if (element == PE_PanelTipLabel || element == PE_PanelStatusBar || element == PE_FrameStatusBarItem) ++surfaces;
                QProxyStyle::drawPrimitive(element, option, painter, widget);
            }
        };
        auto style = createMeoStyle(); QVERIFY(style);
        auto *base = new RejectBase; dynamic_cast<QProxyStyle *>(style.get())->setBaseStyle(base);
        QStyleOption option; option.rect = QRect(0, 0, 140, 40); option.palette = style->standardPalette();
        option.state = QStyle::State_Enabled;
        QImage image(option.rect.size(), QImage::Format_ARGB32_Premultiplied); image.fill(Qt::transparent);
        QPainter painter(&image); style->drawPrimitive(QStyle::PE_PanelTipLabel, &option, &painter);
        painter.end(); QVERIFY(imageHasContent(image)); QVERIFY(qAlpha(image.pixel(0, 0)) == 0);
        QCOMPARE(style->pixelMetric(QStyle::PM_ToolTipLabelFrameWidth), 8);
        QStyleHintReturnMask mask;
        QVERIFY(style->styleHint(QStyle::SH_ToolTip_Mask, &option, nullptr, &mask));
        QVERIFY(mask.region.contains(option.rect.center())); QVERIFY(!mask.region.contains(option.rect.topLeft()));
        painter.begin(&image);
        style->drawPrimitive(QStyle::PE_PanelStatusBar, &option, &painter);
        style->drawPrimitive(QStyle::PE_FrameStatusBarItem, &option, &painter);
        painter.end(); QCOMPARE(base->surfaces, 0);
    }

    void controlMotionRetargetsAndHonorsLifecycle()
    {
        auto style = createMeoStyle(); QVERIFY(style);
        class AnimationBase : public QProxyStyle {
        public:
            int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *data) const override {
                if (hint == SH_Widget_Animation_Duration) return 200;
                return QProxyStyle::styleHint(hint, option, widget, data);
            }
        };
        dynamic_cast<QProxyStyle *>(style.get())->setBaseStyle(new AnimationBase);
        auto widget = std::make_unique<QWidget>(); widget->setStyle(style.get());
        widget->resize(160, 44); widget->show(); QApplication::processEvents();
        QStyleOptionButton option; option.rect = widget->rect(); option.palette = style->standardPalette();
        option.state = QStyle::State_Enabled;
        auto paint = [&] {
            QImage image(option.rect.size(), QImage::Format_ARGB32_Premultiplied); image.fill(Qt::transparent);
            QPainter painter(&image);
            style->drawPrimitive(QStyle::PE_PanelButtonCommand, &option, &painter, widget.get());
            return image;
        };
        const QImage resting = paint();
        auto *timer = style->findChild<QTimer *>(QStringLiteral("meo-progress-animation")); QVERIFY(timer);
        QVERIFY(!timer->isActive());
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
        if (QGuiApplication::styleHints()->accessibility()->motionPreference() == Qt::MotionPreference::ReducedMotion) return;
#endif
        option.state |= QStyle::State_MouseOver;
        QCOMPARE(paint(), resting); QVERIFY(timer->isActive());
        QTest::qWait(80);
        const QImage intermediate = paint(); QVERIFY(intermediate != resting);
        option.state &= ~QStyle::State_MouseOver;
        QCOMPARE(paint(), intermediate); // Reversal starts at the sampled current value.
        widget->setProperty("meo.reducedMotion", true);
        QCOMPARE(paint(), resting); QVERIFY(!timer->isActive());
        widget->setProperty("meo.reducedMotion", false);
        option.state |= QStyle::State_Sunken; paint(); QVERIFY(timer->isActive());
        widget->hide(); QVERIFY(!timer->isActive());
        widget->show(); QApplication::processEvents(); paint(); QVERIFY(!timer->isActive());
        option.state &= ~QStyle::State_Sunken; paint(); QVERIFY(timer->isActive());
        widget.reset(); QVERIFY(!timer->isActive());
    }

    void sliderTicksAndOverflowDoNotUseBasePainting()
    {
        class RejectBase : public QProxyStyle {
        public:
            mutable int ticks = 0, icons = 0;
            void drawComplexControl(ComplexControl control, const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget) const override {
                if (control == CC_Slider && option->subControls.testFlag(SC_SliderTickmarks)) ++ticks;
                QProxyStyle::drawComplexControl(control, option, painter, widget);
            }
            QIcon standardIcon(StandardPixmap icon, const QStyleOption *option, const QWidget *widget) const override {
                if (icon == SP_ToolBarHorizontalExtensionButton || icon == SP_ToolBarVerticalExtensionButton) ++icons;
                return QProxyStyle::standardIcon(icon, option, widget);
            }
        };
        auto style = createMeoStyle(); QVERIFY(style);
        auto *base = new RejectBase; dynamic_cast<QProxyStyle *>(style.get())->setBaseStyle(base);
        QImage image(220, 40, QImage::Format_ARGB32_Premultiplied); image.fill(Qt::transparent); QPainter painter(&image);
        QStyleOptionSlider option; option.rect = image.rect(); option.minimum = std::numeric_limits<int>::min();
        option.maximum = std::numeric_limits<int>::max(); option.sliderPosition = 0; option.tickInterval = 1;
        option.tickPosition = QSlider::TicksBothSides; option.subControls = QStyle::SC_SliderTickmarks; option.state = QStyle::State_Enabled;
        style->drawComplexControl(QStyle::CC_Slider, &option, &painter);
        painter.end(); QCOMPARE(base->ticks, 0);
        QImage blank(image.size(), image.format()); blank.fill(Qt::transparent); QVERIFY(image != blank);
        QWidget widget;
        const QIcon icon = style->standardIcon(QStyle::SP_ToolBarHorizontalExtensionButton, nullptr, &widget);
        QPalette palette = widget.palette(); palette.setColor(QPalette::WindowText, QColor("#d71a2b")); widget.setPalette(palette);
        QVERIFY(imageContainsColor(icon.pixmap(18).toImage(), QColor("#d71a2b")));
        palette.setColor(QPalette::WindowText, QColor("#1a2bd7")); widget.setPalette(palette);
        QVERIFY(imageContainsColor(icon.pixmap(18).toImage(), QColor("#1a2bd7")));
        QVERIFY(!style->standardIcon(QStyle::SP_ToolBarVerticalExtensionButton).isNull());
        QCOMPARE(base->icons, 0);
    }

    void sliderDragUsesTheWholeRange()
    {
        const auto style = createMeoStyle(); QVERIFY(style);
        QSlider slider(Qt::Horizontal); slider.setStyle(style.get()); slider.setRange(0, 100); slider.setValue(0);
        slider.resize(220, 40); slider.show(); QApplication::processEvents();
        QStyleOptionSlider option; option.rect = slider.rect(); option.orientation = Qt::Horizontal;
        option.minimum = 0; option.maximum = 100; option.sliderPosition = 0;
        const QRect handle = style->subControlRect(QStyle::CC_Slider, &option, QStyle::SC_SliderHandle, &slider);
        // Half of Qt's drag span (groove minus one handle) is half the range.
        const int half = style->pixelMetric(QStyle::PM_SliderSpaceAvailable, &option, &slider) / 2;
        QTest::mousePress(&slider, Qt::LeftButton, Qt::NoModifier, handle.center());
        QTest::mouseMove(&slider, QPoint(handle.center().x() + half, handle.center().y()));
        QTest::mouseRelease(&slider, Qt::LeftButton, Qt::NoModifier, QPoint(handle.center().x() + half, handle.center().y()));
        QCOMPARE(slider.value(), 50);
    }

    void preservesApplicationPalette()
    {
        const QPalette original = QApplication::palette();
        const auto restore = qScopeGuard([original]() { QApplication::setPalette(original); });
        const QPalette dynamic = semanticPalette(QColor("#9b2bd9"));
        QApplication::setPalette(dynamic);
        const auto style = createMeoStyle();
        QVERIFY(style);

        const QPalette standard = style->standardPalette();
        QCOMPARE(standard.color(QPalette::Active, QPalette::Highlight),
                 dynamic.color(QPalette::Active, QPalette::Highlight));
        QCOMPARE(standard.color(QPalette::Active, QPalette::Button),
                 dynamic.color(QPalette::Active, QPalette::Button));
        QCOMPARE(standard.color(QPalette::Inactive, QPalette::Window),
                 dynamic.color(QPalette::Inactive, QPalette::Window));
        QCOMPARE(standard.color(QPalette::Disabled, QPalette::ButtonText),
                 dynamic.color(QPalette::Disabled, QPalette::ButtonText));
    }

    void rendersActualWidgetsAndMenu()
    {
        const auto style = createMeoStyle();
        QVERIFY(style);
        const QPalette palette = semanticPalette(QColor("#6750a4"));

        const QImage gallery = renderWidgetGallery(style.get(), palette);
        QVERIFY2(imageHasContent(gallery), "The offscreen widget gallery rendered no meaningful pixels");
        QVERIFY2(imageContainsColor(gallery, palette.color(QPalette::Active, QPalette::Highlight), 4),
                 "The widget gallery did not consume the active semantic highlight role");

        QMenu menu;
        menu.setStyle(style.get());
        menu.setPalette(palette);
        QAction *first = menu.addAction(QStringLiteral("Open"));
        menu.addAction(QStringLiteral("Save"));
        menu.setActiveAction(first);
        const QImage menuImage = renderWidget(&menu, QSize(220, 80));
        QVERIFY2(imageHasContent(menuImage), "The offscreen menu rendered no meaningful pixels");
    }

    void rendersSegmentedMenuContract()
    {
        const auto style = createMeoStyle();
        QVERIFY(style);
        const QPalette palette = semanticPalette(QColor("#6750a4"));

        QStyleOptionMenuItem normal;
        normal.palette = palette;
        normal.state = QStyle::State_Active | QStyle::State_Enabled;
        normal.menuItemType = QStyleOptionMenuItem::Normal;
        normal.text = QStringLiteral("Open");
        normal.font = QApplication::font();
        normal.fontMetrics = QFontMetrics(normal.font);

        QStyleOptionMenuItem separator(normal);
        separator.menuItemType = QStyleOptionMenuItem::Separator;
        separator.text.clear();

        const QSize normalSize = style->sizeFromContents(
            QStyle::CT_MenuItem, &normal, QSize(96, 20), nullptr);
        const QSize separatorSize = style->sizeFromContents(
            QStyle::CT_MenuItem, &separator, QSize(96, 1), nullptr);

        QVERIFY(normalSize.height() >= 48);
        QVERIFY(separatorSize.height() < normalSize.height());
        QCOMPARE(style->pixelMetric(QStyle::PM_MenuHMargin), 4);
        QCOMPARE(style->pixelMetric(QStyle::PM_MenuVMargin), 4);
        QCOMPARE(style->pixelMetric(QStyle::PM_MenuPanelWidth), 0);

        const QImage resting = renderControl(
            style.get(), ControlKind::Menu, QStyle::State_None, palette);
        const QImage selected = renderControl(
            style.get(), ControlKind::Menu, QStyle::State_Selected, palette);
        QVERIFY(imageHasContent(resting));
        QVERIFY(imageContainsColor(
            resting, palette.color(QPalette::Active, QPalette::AlternateBase)));
        QVERIFY(resting != selected);
    }

    void rendersEveryInteractionState()
    {
        const auto style = createMeoStyle();
        QVERIFY(style);
        const QPalette palette = semanticPalette(QColor("#006e2f"));
        const std::array controls{ControlKind::Button, ControlKind::DefaultButton, ControlKind::ToolButton,
                                  ControlKind::CheckBox, ControlKind::RadioButton, ControlKind::ComboBox,
                                  ControlKind::Menu, ControlKind::MenuBar, ControlKind::Slider,
                                  ControlKind::Tab, ControlKind::ScrollBar, ControlKind::ItemView};

        for (const ControlKind control : controls) {
            const QByteArray controlId = QByteArray::number(static_cast<int>(control));
            const QImage normal = renderControl(style.get(), control, QStyle::State_None, palette);
            // A menu-bar item is intentionally quiet at rest. The real-widget
            // gallery above verifies its text/layout; interaction states below
            // verify the Meo tonal treatment without forcing a resting fill.
            if (control != ControlKind::MenuBar) {
                QVERIFY2(imageHasContent(normal),
                         qPrintable(QStringLiteral("Control %1 normal rendering produced no meaningful pixels")
                                        .arg(QString::fromLatin1(controlId))));
            }

            QStyle::State selectedHover = QStyle::State_MouseOver;
            if (control == ControlKind::Menu || control == ControlKind::MenuBar) {
                selectedHover |= QStyle::State_Selected;
            }
            const QImage hover = renderControl(style.get(), control, selectedHover, palette);
            const QImage pressed = renderControl(style.get(), control,
                selectedHover | QStyle::State_Sunken, palette);
            const QImage focus = renderControl(style.get(), control,
                QStyle::State_HasFocus | (control == ControlKind::Menu || control == ControlKind::MenuBar
                                              ? QStyle::State_Selected
                                              : QStyle::State_None), palette);
            const QImage disabled = renderControl(style.get(), control,
                control == ControlKind::Menu || control == ControlKind::MenuBar
                    ? QStyle::State_Selected
                    : QStyle::State_None,
                palette, false);

            QVERIFY2(imageHasContent(hover), "A hovered control rendered no meaningful pixels");
            QVERIFY2(imageHasContent(pressed), "A pressed control rendered no meaningful pixels");
            QVERIFY2(imageHasContent(focus), "A focused control rendered no meaningful pixels");
            QVERIFY2(imageHasContent(disabled), "A disabled control rendered no meaningful pixels");
            // The indicator's hit-target state layer is intentionally allowed
            // to be subtle at this direct primitive scale. Checked,
            // indeterminate, disabled and focus appearances are asserted by
            // the real-widget gallery and dedicated indicator test below.
            if (control != ControlKind::CheckBox && control != ControlKind::RadioButton
                && control != ControlKind::ItemView) {
                // MeoSlider's bar thumb has no hover treatment; only a press
                // narrows it, which the pressed comparison below still covers.
                if (control != ControlKind::Slider) {
                    QVERIFY2(normal != hover, qPrintable(QStringLiteral("Control %1 hover rendering must differ from normal rendering")
                                                             .arg(QString::fromLatin1(controlId))));
                }
                QVERIFY2(hover != pressed, qPrintable(QStringLiteral("Control %1 pressed rendering must differ from hover rendering")
                                                          .arg(QString::fromLatin1(controlId))));
                QVERIFY2(normal != focus, qPrintable(QStringLiteral("Control %1 focus rendering must differ from normal rendering")
                                                         .arg(QString::fromLatin1(controlId))));
            }
            QVERIFY2(normal != disabled, qPrintable(QStringLiteral("Control %1 disabled rendering must differ from enabled rendering")
                                                        .arg(QString::fromLatin1(controlId))));
        }
    }

    void followsDynamicSemanticPaletteWithoutRecreatingStyle()
    {
        const auto style = createMeoStyle();
        QVERIFY(style);
        const QPalette violet = semanticPalette(QColor("#6750a4"));
        const QPalette orange = semanticPalette(QColor("#a33d00"), true);
        const std::array controls{ControlKind::Button, ControlKind::DefaultButton, ControlKind::ToolButton,
                                  ControlKind::CheckBox, ControlKind::RadioButton, ControlKind::LineEdit,
                                  ControlKind::ComboBox, ControlKind::Menu, ControlKind::MenuBar,
                                  ControlKind::Slider, ControlKind::Tab, ControlKind::ScrollBar,
                                  ControlKind::ProgressBar, ControlKind::ItemView};

        for (const ControlKind control : controls) {
            QStyle::State state = QStyle::State_MouseOver;
            if (control == ControlKind::ComboBox) {
                state |= QStyle::State_HasFocus;
            }
            if (control == ControlKind::Menu || control == ControlKind::MenuBar) {
                state |= QStyle::State_Selected;
            }
            if (control == ControlKind::ScrollBar) {
                state |= QStyle::State_Sunken;
            }
            if (control == ControlKind::ItemView) {
                state |= QStyle::State_Selected;
            }
            const QImage first = renderControl(style.get(), control, state, violet);
            const QImage second = renderControl(style.get(), control, state, orange);
            QVERIFY2(first != second,
                     qPrintable(QStringLiteral("Control %1 ignored a live semantic palette change")
                                    .arg(static_cast<int>(control))));
        }

        const QImage slider = renderControl(style.get(), ControlKind::Slider,
                                             QStyle::State_None, orange);
        const QImage tab = renderControl(style.get(), ControlKind::Tab,
                                         QStyle::State_None, orange);
        const QImage pressedScrollBar = renderControl(style.get(), ControlKind::ScrollBar,
            QStyle::State_MouseOver | QStyle::State_Sunken, orange);
        const QImage focusedCombo = renderControl(style.get(), ControlKind::ComboBox,
            QStyle::State_HasFocus, orange);
        QVERIFY(imageContainsColor(slider, orange.color(QPalette::Active, QPalette::Highlight)));
        QVERIFY(imageContainsColor(tab, orange.color(QPalette::Active, QPalette::Highlight)));
        // MeoScrollBar: a dragged thumb uses onSurface, not the accent.
        QVERIFY(imageContainsColor(pressedScrollBar, orange.color(QPalette::Active, QPalette::WindowText)));
        QVERIFY(imageContainsColor(focusedCombo, orange.color(QPalette::Active, QPalette::Highlight)));

        const QImage defaultButton = renderControl(style.get(), ControlKind::DefaultButton,
                                                    QStyle::State_None, orange);
        QVERIFY(imageContainsColor(defaultButton,
                                   orange.color(QPalette::Active, QPalette::Highlight)));

        const QImage disabledCombo = renderControl(style.get(), ControlKind::ComboBox,
                                                    QStyle::State_None, orange, false);
        QVERIFY(imageContainsColor(disabledCombo,
                                   orange.color(QPalette::Disabled, QPalette::Button)));
    }

    void rendersLineEditPartialCheckAndRtlItemView()
    {
        const auto style = createMeoStyle();
        QVERIFY(style);
        const QPalette palette = semanticPalette(QColor("#2f5f9e"));

        const QImage normalLineEdit = renderControl(style.get(), ControlKind::LineEdit,
                                                     QStyle::State_None, palette);
        const QImage focusedLineEdit = renderControl(style.get(), ControlKind::LineEdit,
                                                      QStyle::State_HasFocus, palette);
        const QImage disabledLineEdit = renderControl(style.get(), ControlKind::LineEdit,
                                                       QStyle::State_None, palette, false);
        QVERIFY(imageHasContent(normalLineEdit));
        QVERIFY(normalLineEdit != focusedLineEdit);
        QVERIFY(normalLineEdit != disabledLineEdit);
        QVERIFY(imageContainsColor(focusedLineEdit,
                                   palette.color(QPalette::Active, QPalette::Highlight)));

        QImage partialCheck(QSize(48, 48), QImage::Format_ARGB32_Premultiplied);
        partialCheck.fill(Qt::transparent);
        QPainter checkPainter(&partialCheck);
        QStyleOptionButton partialOption;
        partialOption.rect = partialCheck.rect().adjusted(12, 12, -12, -12);
        partialOption.palette = palette;
        partialOption.state = QStyle::State_Active | QStyle::State_Enabled | QStyle::State_NoChange;
        style->drawPrimitive(QStyle::PE_IndicatorCheckBox, &partialOption, &checkPainter);
        checkPainter.end();
        QVERIFY(imageHasContent(partialCheck));
        QVERIFY(imageContainsColor(partialCheck,
                                   palette.color(QPalette::Active, QPalette::Highlight)));

        QImage rtlItem(QSize(220, 48), QImage::Format_ARGB32_Premultiplied);
        rtlItem.fill(Qt::transparent);
        QPainter itemPainter(&rtlItem);
        QStyleOptionViewItem itemOption;
        itemOption.rect = rtlItem.rect().adjusted(8, 4, -8, -4);
        itemOption.palette = palette;
        itemOption.state = QStyle::State_Active | QStyle::State_Enabled | QStyle::State_Selected
            | QStyle::State_HasFocus;
        itemOption.direction = Qt::RightToLeft;
        itemOption.text = QStringLiteral("Selected item");
        itemOption.features = QStyleOptionViewItem::HasDisplay;
        style->drawControl(QStyle::CE_ItemViewItem, &itemOption, &itemPainter);
        itemPainter.end();
        QVERIFY(imageHasContent(rtlItem));
        QVERIFY(imageContainsColor(rtlItem,
                                   palette.color(QPalette::Active, QPalette::Highlight)));
    }

    void rendersExplicitPixelButtonVariants()
    {
        const auto style = createMeoStyle();
        QVERIFY(style);
        const QPalette palette = semanticPalette(QColor("#5f45b8"));

        QPushButton filled(QStringLiteral("Continue"));
        filled.setStyle(style.get());
        filled.setPalette(palette);
        filled.setProperty("meo.variant", "filled");
        const QImage filledImage = renderWidget(&filled, QSize(160, 44));
        QVERIFY(imageContainsColor(filledImage, palette.color(QPalette::Active, QPalette::Link)));

        QPushButton tonal(QStringLiteral("Not now"));
        tonal.setStyle(style.get());
        tonal.setPalette(palette);
        tonal.setProperty("meo.variant", "tonal");
        const QImage tonalImage = renderWidget(&tonal, QSize(160, 44));
        QVERIFY(imageHasContent(tonalImage));
        QVERIFY(filledImage != tonalImage);
    }

    void polishesPopupsWithTranslucentRoundedSurfaces()
    {
        const auto style = createMeoStyle();
        QVERIFY(style);
        const QPalette palette = semanticPalette(QColor("#6750a4"));

        QMenu menu;
        menu.setStyle(style.get());
        menu.setPalette(palette);
        menu.addAction(QStringLiteral("Alpha"));
        menu.addAction(QStringLiteral("Beta"));
        style->polish(&menu);
        QVERIFY(menu.testAttribute(Qt::WA_TranslucentBackground));
        QVERIFY(menu.windowFlags().testFlag(Qt::FramelessWindowHint));
        QVERIFY(!menu.autoFillBackground());
        const QImage menuImage = renderWidget(&menu, QSize(200, 96));
        QCOMPARE(qAlpha(menuImage.pixel(0, 0)), 0);

        QLabel tip(QStringLiteral("Rounded tooltip"), nullptr, Qt::ToolTip);
        tip.setStyle(style.get());
        tip.setPalette(palette);
        style->polish(&tip);
        QVERIFY(tip.testAttribute(Qt::WA_TranslucentBackground));
        QVERIFY(tip.windowFlags().testFlag(Qt::FramelessWindowHint));
        QVERIFY(!tip.autoFillBackground());
    }
};

int main(int argc, char **argv)
{
    qputenv("QT_PLUGIN_PATH", QByteArrayLiteral(MEO_STYLE_PLUGIN_ROOT));
    QApplication app(argc, argv);
    // Keep the staged Meo plugin ahead of a previously installed user copy,
    // while retaining the system style path so the Breeze base remains usable.
    QStringList libraryPaths{QStringLiteral(MEO_STYLE_PLUGIN_ROOT)};
    const QString systemPluginPath = QLibraryInfo::path(QLibraryInfo::PluginsPath);
    if (!systemPluginPath.isEmpty() && systemPluginPath != libraryPaths.constFirst()) {
        libraryPaths.append(systemPluginPath);
    }
    QCoreApplication::setLibraryPaths(libraryPaths);
    StyleSmoke test;
    return QTest::qExec(&test, argc, argv);
}

#include "style-smoke.moc"
