#pragma once

#include <KConfigWatcher>
#include <QAbstractTableModel>
#include <QMainWindow>
#include <QRectF>
#include <QSortFilterProxyModel>
#include <QStyledItemDelegate>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>
#include <QWidget>

class QCheckBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class QPushButton;
class QStackedWidget;
class QTableView;
class QTextEdit;
class QVBoxLayout;
class QVariantAnimation;
class PerformanceController;
class TaskManagerController;
namespace MeoDiagnostics {
class DiagnosticsController;
}

struct PixelPalette {
    bool dark = false;
    QColor bg;
    QColor surface;
    QColor surfaceLow;
    QColor surfaceHigh;
    QColor surfaceHighest;
    QColor text;
    QColor muted;
    QColor primary;
    QColor onPrimary;
    QColor primaryContainer;
    QColor onPrimaryContainer;
    QColor secondary;
    QColor secondaryContainer;
    QColor tertiary;
    QColor outline;
    QColor outlineVariant;
    QColor danger;
    QColor dangerContainer;
};

class PixelNavBar final : public QWidget
{
    Q_OBJECT
public:
    struct Tab {
        QString id;
        QString label;
    };

    explicit PixelNavBar(QWidget *parent = nullptr);

    void setTabs(const QList<Tab> &tabs);
    void setCurrentIndex(int index, bool animate = true);
    int currentIndex() const { return m_currentIndex; }
    void setPalette(const PixelPalette &palette);

Q_SIGNALS:
    void tabSelected(int index);

protected:
    QSize sizeHint() const override;
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    QRectF tabRect(int index) const;

    QList<Tab> m_tabs;
    int m_currentIndex = 0;
    int m_hoverIndex = -1;
    QRectF m_indicatorRect;
    QRectF m_animStartRect;
    QRectF m_animEndRect;
    QVariantAnimation *m_anim = nullptr;
    PixelPalette m_palette;
};

class SparklineWidget final : public QWidget
{
    Q_OBJECT
public:
    explicit SparklineWidget(QWidget *parent = nullptr);

    void setSeries(const QVector<double> &primary,
                   const QVector<double> &secondary = {},
                   double maximum = 0.0);
    void setColors(const QColor &primary, const QColor &secondary, const QColor &grid);
    void setShowGrid(bool show);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QVector<double> m_primary;
    QVector<double> m_secondary;
    double m_maximum = 0.0;
    QColor m_primaryColor;
    QColor m_secondaryColor;
    QColor m_gridColor;
    bool m_showGrid = false;
};

class ResourceListDelegate final : public QStyledItemDelegate
{
    Q_OBJECT
public:
    explicit ResourceListDelegate(QObject *parent = nullptr);
    void setPalette(const PixelPalette &palette);
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;

private:
    PixelPalette m_palette;
};

class CoreGridWidget final : public QWidget
{
    Q_OBJECT
public:
    explicit CoreGridWidget(QWidget *parent = nullptr);
    void setCores(const QVariantList &cores);
    void setPalette(const PixelPalette &palette);

protected:
    QSize sizeHint() const override;
    void paintEvent(QPaintEvent *event) override;

private:
    QVariantList m_cores;
    PixelPalette m_palette;
};

class ProcessTableModel final : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Column {
        ColName = 0,
        ColPid,
        ColCategory,
        ColCpu,
        ColMemory,
        ColDisk,
        ColUser,
        ColState,
        ColCount
    };

    explicit ProcessTableModel(QObject *parent = nullptr);

    void setProcesses(const QVariantList &processes, bool grouped, bool tree);
    QVariantMap processAt(int row) const;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

private:
    QVariantList m_rows;
    bool m_grouped = false;
    bool m_tree = false;
};

class ProcessFilterProxyModel final : public QSortFilterProxyModel
{
    Q_OBJECT
public:
    explicit ProcessFilterProxyModel(QObject *parent = nullptr);

    void setSearchText(const QString &text);
    void setCategoryFilter(const QString &category);
    void setUserFilter(const QString &user);
    void setTreeMode(bool tree);
    void setDrilldown(const QString &desktopId, const QVariantList &pids);

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;

private:
    QString m_searchText;
    QString m_categoryFilter = QStringLiteral("all");
    QString m_userFilter;
    bool m_treeMode = false;
    QString m_drilldownDesktopId;
    QList<qint64> m_drilldownPids;
};

class SimpleListTableModel final : public QAbstractTableModel
{
    Q_OBJECT
public:
    explicit SimpleListTableModel(QStringList headers, QObject *parent = nullptr);
    void setRows(const QList<QStringList> &displayRows, const QVariantList &rawRows);
    QVariantMap rawAt(int row) const;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

private:
    QStringList m_headers;
    QList<QStringList> m_displayRows;
    QVariantList m_rawRows;
};

class ServiceFilterProxyModel final : public QSortFilterProxyModel
{
    Q_OBJECT
public:
    explicit ServiceFilterProxyModel(QObject *parent = nullptr);

    void setSearchText(const QString &text);
    void setScopeFilter(const QString &scope); // "all", "user", "system", "issues"

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    QString m_searchText;
    QString m_scopeFilter = QStringLiteral("all");
};

class SystemMonitorWindow final : public QMainWindow
{
    Q_OBJECT
public:
    enum PageIndex {
        PageHealth = 0,
        PageProcesses,
        PagePerformance,
        PageStartup,
        PageServices,
        PageUsers,
        PageDetails,
    };

    explicit SystemMonitorWindow(const QString &initialPage = QStringLiteral("health"),
                                 QWidget *parent = nullptr);
    ~SystemMonitorWindow() override;

    void switchToPage(const QString &pageName);

protected:
    void changeEvent(QEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void setupUi();
    void applyTheme();
    void syncSubscriptions();
    void updateHeader();
    void updateHealth();
    void updateProcesses();
    void updatePerformance();
    void updateStartup();
    void updateServices();
    void updateServiceActionBar();
    void updateUsers();
    void updateProcessDetails();
    void updateSelectedProcessBar();
    void endSelectedProcess(bool force);
    void setCategory(const QString &category);
    void setServiceFilter(const QString &filter);
    void refreshPowerProfiles();
    void setPowerProfile(const QString &profile);

    PerformanceController *m_perf = nullptr;
    TaskManagerController *m_tasks = nullptr;
    MeoDiagnostics::DiagnosticsController *m_diagnostics = nullptr;
    KConfigWatcher::Ptr m_kdeGlobalsWatcher;
    PixelPalette m_palette;

    QLabel *m_titleLabel = nullptr;
    QLabel *m_subtitleLabel = nullptr;
    PixelNavBar *m_navBar = nullptr;
    QPushButton *m_refreshBtn = nullptr;
    QPushButton *m_refreshMenuBtn = nullptr;
    QMenu *m_refreshMenu = nullptr;
    QStackedWidget *m_stack = nullptr;

    // 0: Health
    QLabel *m_healthStatusBadge = nullptr;
    QLabel *m_healthHeadlineLabel = nullptr;
    QLabel *m_healthSummaryLabel = nullptr;
    QLabel *m_healthScanTimeLabel = nullptr;
    QLabel *m_healthCriticalCountLabel = nullptr;
    QLabel *m_healthWarningCountLabel = nullptr;
    QLabel *m_healthInfoCountLabel = nullptr;
    QPushButton *m_healthScanBtn = nullptr;
    struct HealthCardWidgets {
        QLabel *title = nullptr;
        QLabel *value = nullptr;
        QLabel *status = nullptr;
        QLabel *detail = nullptr;
    };
    HealthCardWidgets m_healthCards[6];
    QWidget *m_healthIssuesContainer = nullptr;
    QVBoxLayout *m_healthIssuesLayout = nullptr;

    // 0: Processes
    QWidget *m_userBanner = nullptr;
    QLabel *m_userBannerLabel = nullptr;
    QWidget *m_drilldownBanner = nullptr;
    QLabel *m_drilldownBannerLabel = nullptr;
    QLineEdit *m_searchEdit = nullptr;
    QList<QPushButton *> m_categoryButtons;
    QPushButton *m_groupModeBtn = nullptr;
    QPushButton *m_treeModeBtn = nullptr;
    bool m_groupMode = true;
    bool m_treeMode = false;
    QString m_userFilter;
    QString m_drilldownDesktopId;
    QVariantList m_drilldownPids;
    QString m_drilldownLabel;
    QTableView *m_processTable = nullptr;
    ProcessTableModel *m_processModel = nullptr;
    ProcessFilterProxyModel *m_processProxy = nullptr;
    QLabel *m_selectedInfoLabel = nullptr;
    QPushButton *m_detailsBtn = nullptr;
    QPushButton *m_efficiencyBtn = nullptr;
    QPushButton *m_prioHighBtn = nullptr;
    QPushButton *m_prioNormalBtn = nullptr;
    QPushButton *m_prioLowBtn = nullptr;
    QPushButton *m_endTaskBtn = nullptr;
    QPushButton *m_forceStopBtn = nullptr;
    qint64 m_selectedPid = -1;

    // 1: Performance
    QList<QPushButton *> m_powerProfileBtns;
    QStringList m_powerProfiles;
    QString m_activePowerProfile;
    QListWidget *m_resourceList = nullptr;
    ResourceListDelegate *m_resourceDelegate = nullptr;
    QLabel *m_perfDetailTitle = nullptr;
    QLabel *m_perfDetailSubtitle = nullptr;
    QLabel *m_perfPrimaryMetric = nullptr;
    QLabel *m_perfSecondaryMetric = nullptr;
    QPushButton *m_cpuOverallBtn = nullptr;
    QPushButton *m_cpuCoresBtn = nullptr;
    bool m_cpuShowCores = false;
    QLabel *m_perfGraphCaption = nullptr;
    SparklineWidget *m_perfMainGraph = nullptr;
    CoreGridWidget *m_coreGrid = nullptr;
    QLabel *m_perfStatsLabels[6] = {};
    QLabel *m_perfStatsGrid[6] = {};
    QString m_selectedResourceKey = QStringLiteral("cpu");

    // 2: Startup
    QLineEdit *m_startupSearch = nullptr;
    QTableView *m_startupTable = nullptr;
    SimpleListTableModel *m_startupModel = nullptr;
    QSortFilterProxyModel *m_startupProxy = nullptr;
    QPushButton *m_startupToggleBtn = nullptr;

    // 4: Services
    QLineEdit *m_serviceSearch = nullptr;
    QList<QPushButton *> m_serviceFilterButtons;
    QTableView *m_serviceTable = nullptr;
    SimpleListTableModel *m_serviceModel = nullptr;
    ServiceFilterProxyModel *m_serviceProxy = nullptr;
    QPushButton *m_svcStartBtn = nullptr;
    QPushButton *m_svcStopBtn = nullptr;
    QPushButton *m_svcRestartBtn = nullptr;
    QLabel *m_svcDetailLabel = nullptr;
    QLabel *m_svcAuditLabel = nullptr;

    // 4: Users
    QTableView *m_userTable = nullptr;
    SimpleListTableModel *m_userModel = nullptr;
    QPushButton *m_userViewProcsBtn = nullptr;

    // 5: Details
    QLabel *m_detailTitle = nullptr;
    QLabel *m_detailSubtitle = nullptr;
    QLabel *m_detailFields[8] = {};
    QLabel *m_detailLabels[8] = {};
    QTextEdit *m_detailCmdEdit = nullptr;
    QPushButton *m_detSuspendBtn = nullptr;
    QPushButton *m_detEffBtn = nullptr;
    QPushButton *m_detOpenDirBtn = nullptr;
    QPushButton *m_detCopyCmdBtn = nullptr;
    QPushButton *m_detEndBtn = nullptr;
    QPushButton *m_detKillBtn = nullptr;
};
