#include <QDebug>
#include <QAbstractSocket>
#include <QAbstractItemView>
#include <QCoreApplication>
#include <QDialog>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QDir>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QHostAddress>
#include <QLabel>
#include <QKeyEvent>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSet>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QPainter>
#include <QStandardPaths>
#include <QTime>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QUrl>
#include <QVBoxLayout>

#include "config.h"
#include "dialog.h"
#include "ui_dialog.h"
#include "videoform.h"
#include "../groupcontroller/groupcontroller.h"

#ifdef Q_OS_WIN32
#include <windows.h>
#include <tlhelp32.h>
#include "../util/winutils.h"
#endif

QString s_keyMapPath = "";

const QString &getKeyMapPath()
{
    if (s_keyMapPath.isEmpty()) {
        s_keyMapPath = QString::fromLocal8Bit(qgetenv("QTSCRCPY_KEYMAP_PATH"));
        QFileInfo fileInfo(s_keyMapPath);
        if (s_keyMapPath.isEmpty() || !fileInfo.isDir()) {
            s_keyMapPath = QCoreApplication::applicationDirPath() + "/keymap";
        }
    }
    return s_keyMapPath;
}

static QString cleanConnectText(QString text)
{
    text = text.trimmed();
    if (text.startsWith("adb connect ", Qt::CaseInsensitive)) {
        text = text.mid(QString("adb connect ").length()).trimmed();
    }
    if (text.contains("×")) {
        text = text.left(text.indexOf("×")).trimmed();
    }
    if (text.contains("脳")) {
        text = text.left(text.indexOf("脳")).trimmed();
    }
    return text;
}

static QString cleanPortText(QString port)
{
    port = port.trimmed();
    while (port.startsWith(":")) {
        port = port.mid(1).trimmed();
    }
    return port;
}

#ifdef Q_OS_WIN32
static QString findRunningAdbPath()
{
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return QString();
    }

    PROCESSENTRY32W entry;
    entry.dwSize = sizeof(entry);
    if (!Process32FirstW(snapshot, &entry)) {
        CloseHandle(snapshot);
        return QString();
    }

    do {
        if (QString::fromWCharArray(entry.szExeFile).compare("adb.exe", Qt::CaseInsensitive) != 0) {
            continue;
        }

        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
        if (!process) {
            continue;
        }

        wchar_t path[MAX_PATH] = {0};
        DWORD size = MAX_PATH;
        if (QueryFullProcessImageNameW(process, 0, path, &size)) {
            CloseHandle(process);
            CloseHandle(snapshot);
            return QString::fromWCharArray(path, static_cast<int>(size));
        }

        CloseHandle(process);
    } while (Process32NextW(snapshot, &entry));

    CloseHandle(snapshot);
    return QString();
}
#endif

static bool parseAdbConnectAddress(const QString &input,
                                   const QString &portInput,
                                   const QString &portPlaceholder,
                                   QString &host,
                                   QString &port)
{
    QString text = cleanConnectText(input);
    host.clear();
    port.clear();

    if (text.isEmpty()) {
        return false;
    }

    QUrl url;
    if (text.contains("://")) {
        url = QUrl(text);
    } else if (text.startsWith("//")) {
        url = QUrl("adb:" + text);
    } else if (text.contains("/") || text.contains("@") || text.contains(":")) {
        url = QUrl("adb://" + text);
    }

    if (url.isValid() && !url.host().isEmpty()) {
        host = url.host().trimmed();
        if (url.port() > 0) {
            port = QString::number(url.port());
        }
    }

    if (host.isEmpty()) {
        QString addr = text;
        int slashIndex = addr.indexOf("/");
        if (slashIndex >= 0) {
            addr = addr.left(slashIndex);
        }
        int atIndex = addr.lastIndexOf("@");
        if (atIndex >= 0) {
            addr = addr.mid(atIndex + 1);
        }

        int colonIndex = addr.lastIndexOf(":");
        if (colonIndex > 0 && addr.count(":") == 1) {
            host = addr.left(colonIndex).trimmed();
            port = cleanPortText(addr.mid(colonIndex + 1));
        } else {
            host = addr.trimmed();
        }
    }

    if (port.isEmpty()) {
        port = cleanPortText(portInput);
    }
    if (port.isEmpty()) {
        port = cleanPortText(portPlaceholder);
    }

    return !host.isEmpty();
}

class IpHistoryItemDelegate : public QStyledItemDelegate
{
public:
    explicit IpHistoryItemDelegate(QObject *parent = nullptr) : QStyledItemDelegate(parent) {}

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyleOptionViewItem itemOption(option);
        initStyleOption(&itemOption, index);

        QString ip = index.data(Qt::UserRole).toString();
        if (!ip.isEmpty()) {
            itemOption.text = ip;
        }

        QStyledItemDelegate::paint(painter, itemOption, index);

        QRect deleteRect(itemOption.rect.right() - 28, itemOption.rect.top(), 28, itemOption.rect.height());
        painter->save();
        painter->setPen(itemOption.state & QStyle::State_Selected ? Qt::white : QColor(220, 80, 80));
        painter->drawText(deleteRect, Qt::AlignCenter, QString::fromUtf8("×"));
        painter->restore();
    }
};

Dialog::Dialog(QWidget *parent) : QWidget(parent), ui(new Ui::Widget)
{
    ui->setupUi(this);
    initUI();

    updateBootConfig(true);

    on_useSingleModeCheck_clicked();
    ui->autoUpdatecheckBox->setChecked(false);

    connect(&m_autoUpdatetimer, &QTimer::timeout, this, &Dialog::on_updateDevice_clicked);

    connect(&m_adb, &qsc::AdbProcess::adbProcessResult, this, [this](qsc::AdbProcess::ADB_EXEC_RESULT processResult) {
        QString log = "";
        bool newLine = true;
        QStringList args = m_adb.arguments();

        switch (processResult) {
        case qsc::AdbProcess::AER_ERROR_START:
            break;
        case qsc::AdbProcess::AER_SUCCESS_START:
            log = "adb run";
            newLine = false;
            break;
        case qsc::AdbProcess::AER_ERROR_EXEC:
            //log = m_adb.getErrorOut();
            if (args.contains("ifconfig") && args.contains("wlan0")) {
                getIPbyIp();
            }
            break;
        case qsc::AdbProcess::AER_ERROR_MISSING_BINARY:
            log = "adb not found";
            break;
        case qsc::AdbProcess::AER_SUCCESS_EXEC:
            //log = m_adb.getStdOut();
            if (args.contains("devices")) {
                QStringList devices = m_adb.getDevicesSerialFromStdOut();
                ui->serialBox->clear();
                ui->connectedPhoneList->clear();
                for (auto &item : devices) {
                    ui->serialBox->addItem(item);
                    ui->connectedPhoneList->addItem(Config::getInstance().getNickName(item) + "-" + item);
                }
            } else if (args.contains("show") && args.contains("wlan0")) {
                QString ip = m_adb.getDeviceIPFromStdOut();
                if (ip.isEmpty()) {
                    log = "ip not find, connect to wifi?";
                    break;
                }
                ui->deviceIpEdt->setEditText(ip);
            } else if (args.contains("ifconfig") && args.contains("wlan0")) {
                QString ip = m_adb.getDeviceIPFromStdOut();
                if (ip.isEmpty()) {
                    log = "ip not find, connect to wifi?";
                    break;
                }
                ui->deviceIpEdt->setEditText(ip);
            } else if (args.contains("ip -o a")) {
                QString ip = m_adb.getDeviceIPByIpFromStdOut();
                if (ip.isEmpty()) {
                    log = "ip not find, connect to wifi?";
                    break;
                }
                ui->deviceIpEdt->setEditText(ip);
            }
            break;
        }
        if (!log.isEmpty()) {
            outLog(log, newLine);
        }

        if (m_disconnectAllRunning && args.contains("disconnect")) {
            QTimer::singleShot(100, this, &Dialog::disconnectNextQueuedDevice);
        }
    });

    m_hideIcon = new QSystemTrayIcon(this);
    m_hideIcon->setIcon(QIcon(":/image/tray/logo.png"));
    m_menu = new QMenu(this);
    m_quit = new QAction(this);
    m_showWindow = new QAction(this);
    m_showWindow->setText(tr("show"));
    m_quit->setText(tr("quit"));
    m_menu->addAction(m_showWindow);
    m_menu->addAction(m_quit);
    m_hideIcon->setContextMenu(m_menu);
    m_hideIcon->show();
    connect(m_showWindow, &QAction::triggered, this, &Dialog::show);
    connect(m_quit, &QAction::triggered, this, [this]() {
        m_hideIcon->hide();
        qApp->quit();
    });
    connect(m_hideIcon, &QSystemTrayIcon::activated, this, &Dialog::slotActivated);

    connect(&qsc::IDeviceManage::getInstance(), &qsc::IDeviceManage::deviceConnected, this, &Dialog::onDeviceConnected);
    connect(&qsc::IDeviceManage::getInstance(), &qsc::IDeviceManage::deviceDisconnected, this, &Dialog::onDeviceDisconnected);

    QTimer::singleShot(0, this, &Dialog::on_updateDevice_clicked);
}

Dialog::~Dialog()
{
    qDebug() << "~Dialog()";
    updateBootConfig(false);
    qsc::IDeviceManage::getInstance().disconnectAllDevice();
    delete ui;
}

void Dialog::initUI()
{
    setAttribute(Qt::WA_DeleteOnClose);
    //setWindowFlags(windowFlags() | Qt::WindowMinimizeButtonHint | Qt::WindowCloseButtonHint | Qt::CustomizeWindowHint);

    setWindowTitle(Config::getInstance().getTitle());
    ui->languageBox->setItemData(0, "zh_CN");
    ui->languageBox->setItemData(1, "en_US");
    ui->languageBox->setCurrentIndex(qApp->property("uiLanguage").toString() == "zh_CN" ? 0 : 1);
    connect(ui->languageBox, QOverload<int>::of(&QComboBox::activated), this, [this](int index) {
        Config::getInstance().setLanguage(ui->languageBox->itemData(index).toString());
    });
#ifdef Q_OS_LINUX
    // Set window icon (inherits from application icon set in main.cpp)
    // If application icon was set, this will use it automatically
    if (!qApp->windowIcon().isNull()) {
        setWindowIcon(qApp->windowIcon());
    }
#endif

#ifdef Q_OS_WIN32
    WinUtils::setDarkBorderToWindow((HWND)this->winId(), true);
#endif

    ui->bitRateEdit->setValidator(new QIntValidator(1, 99999, this));
    ui->serialBox->setMinimumContentsLength(22);
    ui->serialBox->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);

    ui->maxSizeBox->addItem("640");
    ui->maxSizeBox->addItem("720");
    ui->maxSizeBox->addItem("1080");
    ui->maxSizeBox->addItem("1280");
    ui->maxSizeBox->addItem("1920");
    ui->maxSizeBox->addItem(tr("original"));

    ui->formatBox->addItem("mp4");
    ui->formatBox->addItem("mkv");

    ui->lockOrientationBox->addItem(tr("no lock"));
    ui->lockOrientationBox->addItem("0");
    ui->lockOrientationBox->addItem("90");
    ui->lockOrientationBox->addItem("180");
    ui->lockOrientationBox->addItem("270");
    ui->lockOrientationBox->setCurrentIndex(0);

    // 加载IP历史记录
    loadIpHistory();
    ui->deviceIpEdt->setItemDelegate(new IpHistoryItemDelegate(ui->deviceIpEdt));
    if (ui->deviceIpEdt->view() && ui->deviceIpEdt->view()->viewport()) {
        ui->deviceIpEdt->view()->viewport()->installEventFilter(this);
    }
    connect(ui->deviceIpEdt, QOverload<int>::of(&QComboBox::activated), this, [this](int index) {
        QString ip = ui->deviceIpEdt->itemData(index, Qt::UserRole).toString();
        if (!ip.isEmpty()) {
            ui->deviceIpEdt->setCurrentText(ip);
        }
    });

    // 加载端口历史记录
    loadPortHistory();

    // 为deviceIpEdt添加右键菜单
    if (ui->deviceIpEdt->lineEdit()) {
        ui->deviceIpEdt->lineEdit()->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(ui->deviceIpEdt->lineEdit(), &QWidget::customContextMenuRequested,
                this, &Dialog::showIpEditMenu);
    }
    
    // 为devicePortEdt添加右键菜单
    if (ui->devicePortEdt->lineEdit()) {
        ui->devicePortEdt->lineEdit()->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(ui->devicePortEdt->lineEdit(), &QWidget::customContextMenuRequested,
                this, &Dialog::showPortEditMenu);
    }

    m_scanLanAdbBtns << ui->scanLanAdbDetailBtn;
    for (auto button : m_scanLanAdbBtns) {
        connect(button, &QPushButton::clicked, this, &Dialog::on_scanLanAdbBtn_clicked);
    }

}

void Dialog::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() != QEvent::LanguageChange || !ui) {
        return;
    }

    // Designer also retranslates empty editable combo text; preserve connection input.
    const QString host = ui->deviceIpEdt->currentText();
    const QString port = ui->devicePortEdt->currentText();
    const QSignalBlocker hostBlocker(ui->deviceIpEdt);
    const QSignalBlocker portBlocker(ui->devicePortEdt);
    ui->retranslateUi(this);
    setWindowTitle(Config::getInstance().getTitle());
    ui->deviceIpEdt->setCurrentText(host);
    ui->devicePortEdt->setCurrentText(port);
    ui->languageBox->setCurrentIndex(qApp->property("uiLanguage").toString() == "zh_CN" ? 0 : 1);
    ui->maxSizeBox->setItemText(5, tr("original"));
    ui->lockOrientationBox->setItemText(0, tr("no lock"));
    if (m_showWindow) {
        m_showWindow->setText(tr("show"));
        m_quit->setText(tr("quit"));
    }
    for (auto button : m_scanLanAdbBtns) {
        button->setText(m_lanScanRunning ? tr("扫描中") : tr("扫描"));
    }
    if (m_lanScanDialog) {
        m_lanScanDialog->setWindowTitle(tr("Scan ADB devices"));
        m_lanScanSegmentLabel->setText(tr("LAN segment:"));
        m_lanScanPortLabel->setText(tr("Port:"));
        m_lanScanStartBtn->setText(m_lanScanRunning ? tr("扫描中") : tr("开始扫描"));
        m_lanScanCloseBtn->setText(tr("关闭"));
        if (m_lanScanTotalConnects == 0) {
            m_lanScanStatusLabel->setText(tr("Ready"));
        } else if (m_lanScanRunning) {
            updateLanScanProgress(tr("Connecting adb: %1/%2, running: %3, found: %4")
                                      .arg(m_lanScanFinishedConnects).arg(m_lanScanTotalConnects)
                                      .arg(m_lanScanAdbProcesses.size()).arg(m_lanScanConnectedHosts.size()));
        } else {
            updateLanScanProgress(m_lanScanConnectedHosts.isEmpty()
                                      ? tr("Finished: no adb devices found")
                                      : tr("Finished: %1 device(s) found").arg(m_lanScanConnectedHosts.size()));
        }
        for (int i = 0; i < m_lanScanResultList->count() && i < m_lanScanConnectedHosts.size(); ++i) {
            m_lanScanResultList->item(i)->setText(tr("Found: %1").arg(m_lanScanConnectedHosts.at(i)));
        }
    }
    layout()->invalidate();
    adjustSize();
}

void Dialog::updateBootConfig(bool toView)
{
    if (toView) {
        UserBootConfig config = Config::getInstance().getUserBootConfig();

        if (config.bitRate == 0) {
            ui->bitRateBox->setCurrentText("Mbps");
        } else if (config.bitRate % 1000000 == 0) {
            ui->bitRateEdit->setText(QString::number(config.bitRate / 1000000));
            ui->bitRateBox->setCurrentText("Mbps");
        } else {
            ui->bitRateEdit->setText(QString::number(config.bitRate / 1000));
            ui->bitRateBox->setCurrentText("Kbps");
        }

        ui->maxSizeBox->setCurrentIndex(config.maxSizeIndex);
        ui->formatBox->setCurrentIndex(config.recordFormatIndex);
        ui->recordPathEdt->setText(config.recordPath);
        ui->lockOrientationBox->setCurrentIndex(config.lockOrientationIndex);
        ui->framelessCheck->setChecked(config.framelessWindow);
        ui->recordScreenCheck->setChecked(config.recordScreen);
        ui->notDisplayCheck->setChecked(config.recordBackground);
        ui->useReverseCheck->setChecked(config.reverseConnect);
        ui->fpsCheck->setChecked(config.showFPS);
        ui->alwaysTopCheck->setChecked(config.windowOnTop);
        ui->closeScreenCheck->setChecked(config.autoOffScreen);
        ui->stayAwakeCheck->setChecked(config.keepAlive);
        ui->useSingleModeCheck->setChecked(config.simpleMode);
        ui->autoUpdatecheckBox->setChecked(config.autoUpdateDevice);
        ui->showToolbar->setChecked(config.showToolbar);
    } else {
        UserBootConfig config;

        config.bitRate = getBitRate();
        config.maxSizeIndex = ui->maxSizeBox->currentIndex();
        config.recordFormatIndex = ui->formatBox->currentIndex();
        config.recordPath = ui->recordPathEdt->text();
        config.lockOrientationIndex = ui->lockOrientationBox->currentIndex();
        config.recordScreen = ui->recordScreenCheck->isChecked();
        config.recordBackground = ui->notDisplayCheck->isChecked();
        config.reverseConnect = ui->useReverseCheck->isChecked();
        config.showFPS = ui->fpsCheck->isChecked();
        config.windowOnTop = ui->alwaysTopCheck->isChecked();
        config.autoOffScreen = ui->closeScreenCheck->isChecked();
        config.framelessWindow = ui->framelessCheck->isChecked();
        config.keepAlive = ui->stayAwakeCheck->isChecked();
        config.simpleMode = ui->useSingleModeCheck->isChecked();
        config.autoUpdateDevice = ui->autoUpdatecheckBox->isChecked();
        config.showToolbar = ui->showToolbar->isChecked();

        // 保存当前IP到历史记录
        QString currentIp = ui->deviceIpEdt->currentText().trimmed();
        if (!currentIp.isEmpty()) {
            saveIpHistory(currentIp);
        }

        Config::getInstance().setUserBootConfig(config);
    }
}

void Dialog::execAdbCmd()
{
    if (checkAdbRun()) {
        return;
    }
    QString cmd = ui->adbCommandEdt->text().trimmed();
    outLog("adb " + cmd, false);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    m_adb.execute(ui->serialBox->currentText().trimmed(), cmd.split(" ", Qt::SkipEmptyParts));
#else
    m_adb.execute(ui->serialBox->currentText().trimmed(), cmd.split(" ", QString::SkipEmptyParts));
#endif
}

void Dialog::delayMs(int ms)
{
    QTime dieTime = QTime::currentTime().addMSecs(ms);

    while (QTime::currentTime() < dieTime) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
    }
}

QString Dialog::getGameScript(const QString &fileName)
{
    if (fileName.isEmpty()) {
        return "";
    }

    QFile loadFile(getKeyMapPath() + "/" + fileName);
    if (!loadFile.open(QIODevice::ReadOnly)) {
        outLog("open file failed:" + fileName, true);
        return "";
    }

    QString ret = loadFile.readAll();
    loadFile.close();
    return ret;
}

void Dialog::slotActivated(QSystemTrayIcon::ActivationReason reason)
{
    switch (reason) {
    case QSystemTrayIcon::Trigger:
#ifdef Q_OS_WIN32
        this->show();
#endif
        break;
    default:
        break;
    }
}

bool Dialog::eventFilter(QObject *watched, QEvent *event)
{
    if (ui && ui->deviceIpEdt && ui->deviceIpEdt->view()
            && watched == ui->deviceIpEdt->view()->viewport()
            && event->type() == QEvent::MouseButtonRelease) {
        QMouseEvent *mouseEvent = static_cast<QMouseEvent *>(event);
        QModelIndex index = ui->deviceIpEdt->view()->indexAt(mouseEvent->pos());
        if (index.isValid()) {
            QRect itemRect = ui->deviceIpEdt->view()->visualRect(index);
            QRect deleteRect(itemRect.right() - 28, itemRect.top(), 28, itemRect.height());
            QString ip = ui->deviceIpEdt->itemData(index.row(), Qt::UserRole).toString();
            if (deleteRect.contains(mouseEvent->pos()) && !ip.isEmpty()) {
                Config::getInstance().removeIpHistory(ip);
                QString current = ui->deviceIpEdt->currentText().trimmed();
                if (current.contains("×")) {
                    current = current.left(current.indexOf("×")).trimmed();
                }
                loadIpHistory();
                if (current == ip) {
                    ui->deviceIpEdt->setCurrentText("");
                } else {
                    ui->deviceIpEdt->setCurrentText(current);
                }
                ui->deviceIpEdt->hidePopup();
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void Dialog::closeEvent(QCloseEvent *event)
{
    this->hide();
    if (!Config::getInstance().getTrayMessageShown()) {
        Config::getInstance().setTrayMessageShown(true);
        m_hideIcon->showMessage(tr("Notice"),
                                tr("Hidden here!"),
                                QSystemTrayIcon::Information,
                                3000);
    }
    event->ignore();
}

void Dialog::on_updateDevice_clicked()
{
    if (checkAdbRun()) {
        return;
    }
    outLog("update devices...", false);
    m_adb.execute("", QStringList() << "devices");
}

void Dialog::on_startServerBtn_clicked()
{
    outLog("start server...", false);

    // this is ok that "original" toUshort is 0
    quint16 videoSize = ui->maxSizeBox->currentText().trimmed().toUShort();
    qsc::DeviceParams params;
    params.serial = ui->serialBox->currentText().trimmed();
    params.maxSize = videoSize;
    params.bitRate = getBitRate();
    // on devices with Android >= 10, the capture frame rate can be limited
    params.maxFps = static_cast<quint32>(Config::getInstance().getMaxFps());
    params.closeScreen = ui->closeScreenCheck->isChecked();
    params.useReverse = ui->useReverseCheck->isChecked();
    params.display = !ui->notDisplayCheck->isChecked();
    params.renderExpiredFrames = Config::getInstance().getRenderExpiredFrames();
    if (ui->lockOrientationBox->currentIndex() > 0) {
        params.captureOrientationLock = 1;
        params.captureOrientation = (ui->lockOrientationBox->currentIndex() - 1) * 90;
    }
    params.stayAwake = ui->stayAwakeCheck->isChecked();
    params.recordFile = ui->recordScreenCheck->isChecked();
    params.recordPath = ui->recordPathEdt->text().trimmed();
    params.recordFileFormat = ui->formatBox->currentText().trimmed();
    params.serverLocalPath = getServerPath();
    params.serverRemotePath = Config::getInstance().getServerPath();
    params.pushFilePath = Config::getInstance().getPushFilePath();
    params.gameScript = getGameScript(ui->gameBox->currentText());
    params.logLevel = Config::getInstance().getLogLevel();
    params.codecOptions = Config::getInstance().getCodecOptions();
    params.codecName = Config::getInstance().getCodecName();
    params.scid = QRandomGenerator::global()->bounded(1, 10000) & 0x7FFFFFFF;

    qsc::IDeviceManage::getInstance().connectDevice(params);
}

void Dialog::on_stopServerBtn_clicked()
{
    if (qsc::IDeviceManage::getInstance().disconnectDevice(ui->serialBox->currentText().trimmed())) {
        outLog("stop server");
    }
}

void Dialog::on_wirelessConnectBtn_clicked()
{
    if (checkAdbRun()) {
        return;
    }
    QString host;
    QString port;
    if (!parseAdbConnectAddress(ui->deviceIpEdt->currentText(),
                                ui->devicePortEdt->currentText(),
                                ui->devicePortEdt->lineEdit()->placeholderText(),
                                host,
                                port)) {
        outLog("error: device address is null", false);
        return;
    }

    if (port.isEmpty()) {
        outLog("error: device port is null", false);
        return;
    }

    QString addr = host + ":" + port;

    // 保存地址历史记录 - 只保存host部分,不包含端口
    saveIpHistory(host);

    // 保存端口历史记录
    savePortHistory(port);

    outLog("wireless connect...", false);
    QStringList adbArgs;
    adbArgs << "connect";
    adbArgs << addr;
    m_adb.execute("", adbArgs);
}

void Dialog::on_scanLanAdbBtn_clicked()
{
    showLanScanDialog();
}

void Dialog::startLanScan(const QString &segment)
{
    if (m_lanScanRunning) {
        outLog("LAN adb scan is already running");
        return;
    }

    if (checkAdbRun()) {
        return;
    }

    QWidget *messageParent = m_lanScanDialog ? static_cast<QWidget*>(m_lanScanDialog) : static_cast<QWidget*>(this);
    QString scanSegment = segment.trimmed();
    QString error;
    QStringList hosts = buildLanHosts(scanSegment, &error);
    if (hosts.isEmpty()) {
        QMessageBox::warning(messageParent, tr("Scan ADB devices"), error.isEmpty() ? tr("Invalid LAN segment") : error);
        return;
    }

    QString adbProgram = findAdbProgram();
    if (adbProgram.isEmpty()) {
        QMessageBox::warning(messageParent, tr("Scan ADB devices"), tr("adb not found"));
        return;
    }

    m_lanScanPort = m_lanScanPortEdt ? m_lanScanPortEdt->text().trimmed() : QString::number(getWirelessPort());
    bool portOk = false;
    quint32 port = m_lanScanPort.toUInt(&portOk);
    if (!portOk || port == 0 || port > 65535) {
        QMessageBox::warning(messageParent, tr("Scan ADB devices"), tr("Invalid adb port"));
        return;
    }

    m_lanScanConnectQueue.clear();
    m_lanScanConnectedHosts.clear();
    m_lanScanTotalHosts = 0;
    m_lanScanCheckedHosts = 0;
    m_lanScanConnectQueue = hosts;
    m_lanScanTotalConnects = m_lanScanConnectQueue.size();
    m_lanScanFinishedConnects = 0;
    if (m_lanScanResultList) {
        m_lanScanResultList->clear();
    }
    resetLanScanProgress(m_lanScanTotalConnects);
    setLanScanRunning(true);

    outLog(QString("scan LAN adb devices: %1, port %2, hosts %3")
               .arg(scanSegment)
               .arg(m_lanScanPort)
               .arg(hosts.size()));
    updateLanScanProgress(tr("Connecting adb: 0/%1, concurrent: %2")
                              .arg(m_lanScanTotalConnects)
                              .arg(m_lanScanMaxConcurrent));
    connectNextLanScanHost();
}

void Dialog::on_startAdbdBtn_clicked()
{
    if (checkAdbRun()) {
        return;
    }
    outLog("start devices adbd...", false);
    // adb tcpip 5555
    QStringList adbArgs;
    adbArgs << "tcpip";
    adbArgs << "5555";
    m_adb.execute(ui->serialBox->currentText().trimmed(), adbArgs);
}

void Dialog::outLog(const QString &log, bool newLine)
{
    // avoid sub thread update ui
    QString backLog = log;
    QTimer::singleShot(0, this, [this, backLog, newLine]() {
        ui->outEdit->append(backLog);
        if (newLine) {
            ui->outEdit->append("<br/>");
        }
    });
}

bool Dialog::filterLog(const QString &log)
{
    if (log.contains("app_proces")) {
        return true;
    }
    if (log.contains("Unable to set geometry")) {
        return true;
    }
    return false;
}

bool Dialog::checkAdbRun()
{
    if (m_adb.isRuning()) {
        outLog("wait for the end of the current command to run");
    }
    return m_adb.isRuning();
}

void Dialog::on_getIPBtn_clicked()
{
    if (checkAdbRun()) {
        return;
    }

    outLog("get ip...", false);
    // adb -s P7C0218510000537 shell ifconfig wlan0
    // or
    // adb -s P7C0218510000537 shell ip -f inet addr show wlan0
    QStringList adbArgs;
#if 0
    adbArgs << "shell";
    adbArgs << "ip";
    adbArgs << "-f";
    adbArgs << "inet";
    adbArgs << "addr";
    adbArgs << "show";
    adbArgs << "wlan0";
#else
    adbArgs << "shell";
    adbArgs << "ifconfig";
    adbArgs << "wlan0";
#endif
    m_adb.execute(ui->serialBox->currentText().trimmed(), adbArgs);
}

void Dialog::getIPbyIp()
{
    if (checkAdbRun()) {
        return;
    }

    QStringList adbArgs;
    adbArgs << "shell";
    adbArgs << "ip -o a";

    m_adb.execute(ui->serialBox->currentText().trimmed(), adbArgs);
}

void Dialog::onDeviceConnected(bool success, const QString &serial, const QString &deviceName, const QSize &size)
{
    Q_UNUSED(deviceName);
    if (!success) {
        return;
    }
    auto videoForm = new VideoForm(ui->framelessCheck->isChecked(), Config::getInstance().getSkin(), ui->showToolbar->isChecked());
    videoForm->setSerial(serial);

    qsc::IDeviceManage::getInstance().getDevice(serial)->setUserData(static_cast<void*>(videoForm));
    qsc::IDeviceManage::getInstance().getDevice(serial)->registerDeviceObserver(videoForm);


    videoForm->showFPS(ui->fpsCheck->isChecked());

    if (ui->alwaysTopCheck->isChecked()) {
        videoForm->staysOnTop();
    }

#ifndef Q_OS_WIN32
    // must be show before updateShowSize
    videoForm->show();
#endif
    QString name = Config::getInstance().getNickName(serial);
    if (name.isEmpty()) {
        name = Config::getInstance().getTitle();
    }
    videoForm->setWindowTitle(name + "-" + serial);
    videoForm->updateShowSize(size);

    bool deviceVer = size.height() > size.width();
    QRect rc = Config::getInstance().getRect(serial);
    bool rcVer = rc.height() > rc.width();
    // same width/height rate
    if (rc.isValid() && (deviceVer == rcVer)) {
        // mark: resize is for fix setGeometry magneticwidget bug
        videoForm->resize(rc.size());
        videoForm->setGeometry(rc);
    }

#ifdef Q_OS_WIN32
    // windows是show太早可以看到resize的过程
    QTimer::singleShot(200, videoForm, [videoForm](){videoForm->show();});
#endif

    GroupController::instance().addDevice(serial);
}

void Dialog::onDeviceDisconnected(QString serial)
{
    GroupController::instance().removeDevice(serial);
    auto device = qsc::IDeviceManage::getInstance().getDevice(serial);
    if (!device) {
        return;
    }
    auto data = device->getUserData();
    if (data) {
        VideoForm* vf = static_cast<VideoForm*>(data);
        qsc::IDeviceManage::getInstance().getDevice(serial)->deRegisterDeviceObserver(vf);
        vf->close();
        vf->deleteLater();
    }
}

void Dialog::on_wirelessDisConnectBtn_clicked()
{
    if (checkAdbRun()) {
        return;
    }
    QString host;
    QString port;
    if (!parseAdbConnectAddress(ui->deviceIpEdt->currentText(),
                                ui->devicePortEdt->currentText(),
                                ui->devicePortEdt->lineEdit()->placeholderText(),
                                host,
                                port)) {
        outLog("error: device address is null, skip wireless disconnect", false);
        return;
    }
    if (port.isEmpty()) {
        outLog("error: device port is null, skip wireless disconnect", false);
        return;
    }

    QString addr = host + ":" + port;
    outLog(QString("wireless disconnect %1...").arg(addr), false);
    QStringList adbArgs;
    adbArgs << "disconnect";
    adbArgs << addr;
    m_adb.execute("", adbArgs);
}

void Dialog::on_selectRecordPathBtn_clicked()
{
    QFileDialog::Options options = QFileDialog::DontResolveSymlinks | QFileDialog::ShowDirsOnly;
    QString directory = QFileDialog::getExistingDirectory(this, tr("select path"), "", options);
    ui->recordPathEdt->setText(directory);
}

void Dialog::on_recordPathEdt_textChanged(const QString &arg1)
{
    ui->recordPathEdt->setToolTip(arg1.trimmed());
    ui->notDisplayCheck->setCheckable(!arg1.trimmed().isEmpty());
}

void Dialog::on_adbCommandBtn_clicked()
{
    execAdbCmd();
}

void Dialog::on_stopAdbBtn_clicked()
{
    m_adb.kill();
}

void Dialog::on_clearOut_clicked()
{
    ui->outEdit->clear();
}

void Dialog::on_stopAllServerBtn_clicked()
{
    qsc::IDeviceManage::getInstance().disconnectAllDevice();
    outLog("stop all server");
}

void Dialog::on_disconnectAllBtn_clicked()
{
    if (m_adb.isRuning()) {
        outLog("adb is busy, wait for the current command to finish");
        return;
    }

    m_disconnectAllQueue.clear();
    for (int i = 0; i < ui->serialBox->count(); ++i) {
        QString serial = ui->serialBox->itemText(i).trimmed();
        if (serial.contains(":") && !m_disconnectAllQueue.contains(serial)) {
            m_disconnectAllQueue << serial;
        }
    }

    outLog("disconnect all devices...", false);
    qsc::IDeviceManage::getInstance().disconnectAllDevice();

    if (m_disconnectAllQueue.isEmpty()) {
        outLog("no wireless adb device need disconnect");
        on_updateDevice_clicked();
        return;
    }

    m_disconnectAllRunning = true;
    disconnectNextQueuedDevice();
}

void Dialog::disconnectNextQueuedDevice()
{
    if (!m_disconnectAllRunning) {
        return;
    }

    if (m_disconnectAllQueue.isEmpty()) {
        m_disconnectAllRunning = false;
        outLog("disconnect all done");
        on_updateDevice_clicked();
        return;
    }

    if (m_adb.isRuning()) {
        QTimer::singleShot(100, this, &Dialog::disconnectNextQueuedDevice);
        return;
    }

    QString serial = m_disconnectAllQueue.takeFirst();
    outLog(QString("adb disconnect %1").arg(serial), false);
    QStringList adbArgs;
    adbArgs << "disconnect" << serial;
    m_adb.execute("", adbArgs);
}

void Dialog::on_refreshGameScriptBtn_clicked()
{
    ui->gameBox->clear();
    QDir dir(getKeyMapPath());
    if (!dir.exists()) {
        outLog("keymap directory not find", true);
        return;
    }
    dir.setFilter(QDir::Files | QDir::NoSymLinks);
    QFileInfoList list = dir.entryInfoList();
    QFileInfo fileInfo;
    int size = list.size();
    for (int i = 0; i < size; ++i) {
        fileInfo = list.at(i);
        ui->gameBox->addItem(fileInfo.fileName());
    }
}

void Dialog::on_applyScriptBtn_clicked()
{
    auto curSerial = ui->serialBox->currentText().trimmed();
    auto device = qsc::IDeviceManage::getInstance().getDevice(curSerial);
    if (!device) {
        return;
    }

    device->updateScript(getGameScript(ui->gameBox->currentText()));
}

void Dialog::on_recordScreenCheck_clicked(bool checked)
{
    if (!checked) {
        return;
    }

    QString fileDir(ui->recordPathEdt->text().trimmed());
    if (fileDir.isEmpty()) {
        qWarning() << "please select record save path!!!";
        ui->recordScreenCheck->setChecked(false);
    }
}

void Dialog::on_usbConnectBtn_clicked()
{
    on_stopAllServerBtn_clicked();
    delayMs(200);
    on_updateDevice_clicked();
    delayMs(200);

    int firstUsbDevice = findDeviceFromeSerialBox(false);
    if (-1 == firstUsbDevice) {
        qWarning() << "No use device is found!";
        return;
    }
    ui->serialBox->setCurrentIndex(firstUsbDevice);

    on_startServerBtn_clicked();
}

int Dialog::findDeviceFromeSerialBox(bool wifi)
{
    QString regStr = "\\b(?:(?:25[0-5]|2[0-4][0-9]|[01]?[0-9][0-9]?)\\.){3}(?:25[0-5]|2[0-4][0-9]|[01]?[0-9][0-9]?)\\:([0-9]|[1-9]\\d|[1-9]\\d{2}|[1-9]\\d{3}|[1-5]\\d{4}|6[0-4]\\d{3}|65[0-4]\\d{2}|655[0-2]\\d|6553[0-5])\\b";
#if (QT_VERSION < QT_VERSION_CHECK(6, 0, 0))
    QRegExp regIP(regStr);
#else
    QRegularExpression regIP(regStr);
#endif
    for (int i = 0; i < ui->serialBox->count(); ++i) {
#if (QT_VERSION < QT_VERSION_CHECK(6, 0, 0))
        bool isWifi = regIP.exactMatch(ui->serialBox->itemText(i));
#else
        bool isWifi = regIP.match(ui->serialBox->itemText(i)).hasMatch();
#endif
        bool found = wifi ? isWifi : !isWifi;
        if (found) {
            return i;
        }
    }

    return -1;
}

void Dialog::on_wifiConnectBtn_clicked()
{
    on_updateDevice_clicked();
    delayMs(200);

    int firstUsbDevice = findDeviceFromeSerialBox(false);
    if (-1 == firstUsbDevice) {
        qWarning() << "No use device is found!";
        return;
    }
    ui->serialBox->setCurrentIndex(firstUsbDevice);
    QString usbSerial = ui->serialBox->currentText().trimmed();
    if (qsc::IDeviceManage::getInstance().disconnectDevice(usbSerial)) {
        outLog(QString("stop usb server %1").arg(usbSerial), false);
        delayMs(200);
    }

    on_getIPBtn_clicked();
    delayMs(200);

    on_startAdbdBtn_clicked();
    delayMs(1000);

    on_wirelessConnectBtn_clicked();
    delayMs(2000);

    on_updateDevice_clicked();
    delayMs(200);

    int firstWifiDevice = findDeviceFromeSerialBox(true);
    if (-1 == firstWifiDevice) {
        qWarning() << "No wifi device is found!";
        return;
    }
    ui->serialBox->setCurrentIndex(firstWifiDevice);

    on_startServerBtn_clicked();
}

void Dialog::on_connectedPhoneList_itemDoubleClicked(QListWidgetItem *item)
{
    Q_UNUSED(item);
    ui->serialBox->setCurrentIndex(ui->connectedPhoneList->currentRow());
    on_startServerBtn_clicked();
}

void Dialog::on_updateNameBtn_clicked()
{
    if (ui->serialBox->count() != 0) {
        if (ui->userNameEdt->text().isEmpty()) {
            Config::getInstance().setNickName(ui->serialBox->currentText(), "Phone");
        } else {
            Config::getInstance().setNickName(ui->serialBox->currentText(), ui->userNameEdt->text());
        }

        on_updateDevice_clicked();

        qDebug() << "Update OK!";
    } else {
        qWarning() << "No device is connected!";
    }
}

void Dialog::on_useSingleModeCheck_clicked()
{
    if (ui->useSingleModeCheck->isChecked()) {
        ui->rightWidget->hide();
    } else {
        ui->rightWidget->show();
    }

    adjustSize();
}

void Dialog::on_serialBox_currentIndexChanged(const QString &arg1)
{
    ui->userNameEdt->setText(Config::getInstance().getNickName(arg1));
}

quint32 Dialog::getBitRate()
{
    return ui->bitRateEdit->text().trimmed().toUInt() *
            (ui->bitRateBox->currentText() == QString("Mbps") ? 1000000 : 1000);
}

const QString &Dialog::getServerPath()
{
    static QString serverPath;
    if (serverPath.isEmpty()) {
        serverPath = QString::fromLocal8Bit(qgetenv("QTSCRCPY_SERVER_PATH"));
        QFileInfo fileInfo(serverPath);
        if (serverPath.isEmpty() || !fileInfo.isFile()) {
            serverPath = QCoreApplication::applicationDirPath() + "/scrcpy-server";
        }
    }
    return serverPath;
}

void Dialog::on_startAudioBtn_clicked()
{
    if (ui->serialBox->count() == 0) {
        qWarning() << "No device is connected!";
        return;
    }

    m_audioOutput.start(ui->serialBox->currentText(), 28200);
}

void Dialog::on_stopAudioBtn_clicked()
{
    m_audioOutput.stop();
}

void Dialog::on_installSndcpyBtn_clicked()
{
    if (ui->serialBox->count() == 0) {
        qWarning() << "No device is connected!";
        return;
    }
    m_audioOutput.installonly(ui->serialBox->currentText(), 28200);
}

void Dialog::on_autoUpdatecheckBox_toggled(bool checked)
{
    if (checked) {
        m_autoUpdatetimer.start(5000);
    } else {
        m_autoUpdatetimer.stop();
    }
}

void Dialog::loadIpHistory()
{
    QStringList ipList = Config::getInstance().getIpHistory();
    ui->deviceIpEdt->clear();
    for (const QString &ip : ipList) {
        ui->deviceIpEdt->addItem(ip, ip);
    }
    ui->deviceIpEdt->setContentsMargins(0, 0, 0, 0);

    if (ui->deviceIpEdt->lineEdit()) {
        ui->deviceIpEdt->lineEdit()->setMaxLength(128);
        ui->deviceIpEdt->lineEdit()->setPlaceholderText("192.168.0.1");
    }
}

void Dialog::saveIpHistory(const QString &ip)
{
    if (ip.isEmpty()) {
        return;
    }
    
    Config::getInstance().saveIpHistory(ip);
    
    // 更新ComboBox
    loadIpHistory();
    ui->deviceIpEdt->setCurrentText(ip);
}

void Dialog::showIpEditMenu(const QPoint &pos)
{
    QMenu *menu = ui->deviceIpEdt->lineEdit()->createStandardContextMenu();
    menu->addSeparator();
    
    QAction *clearHistoryAction = new QAction(tr("Clear History"), menu);
    connect(clearHistoryAction, &QAction::triggered, this, [this]() {
        Config::getInstance().clearIpHistory();
        loadIpHistory();
    });
    
    menu->addAction(clearHistoryAction);
    menu->exec(ui->deviceIpEdt->lineEdit()->mapToGlobal(pos));
    delete menu;
}

void Dialog::loadPortHistory()
{
    QStringList portList = Config::getInstance().getPortHistory();
    ui->devicePortEdt->clear();
    ui->devicePortEdt->addItems(portList);
    ui->devicePortEdt->setContentsMargins(0, 0, 0, 0);

    if (ui->devicePortEdt->lineEdit()) {
        ui->devicePortEdt->lineEdit()->setMaxLength(6);
        ui->devicePortEdt->lineEdit()->setPlaceholderText("5555");
    }
}

void Dialog::savePortHistory(const QString &port)
{
    if (port.isEmpty()) {
        return;
    }
    
    Config::getInstance().savePortHistory(port);
    
    // 更新ComboBox
    loadPortHistory();
    ui->devicePortEdt->setCurrentText(port);
}

void Dialog::showPortEditMenu(const QPoint &pos)
{
    QMenu *menu = ui->devicePortEdt->lineEdit()->createStandardContextMenu();
    menu->addSeparator();
    
    QAction *clearHistoryAction = new QAction(tr("Clear History"), menu);
    connect(clearHistoryAction, &QAction::triggered, this, [this]() {
        Config::getInstance().clearPortHistory();
        loadPortHistory();
    });
    
    menu->addAction(clearHistoryAction);
    menu->exec(ui->devicePortEdt->lineEdit()->mapToGlobal(pos));
    delete menu;
}

QString Dialog::defaultLanSegment() const
{
    QString ip = ui->deviceIpEdt->currentText().trimmed();
    if (ip.contains("×")) {
        ip = ip.left(ip.indexOf("×")).trimmed();
    }
    if (ip.contains(":")) {
        ip = ip.left(ip.indexOf(":"));
    }

    QStringList parts = ip.split(".");
    if (parts.size() == 4) {
        bool ok = true;
        for (const QString &part : parts) {
            bool partOk = false;
            int value = part.toInt(&partOk);
            ok = ok && partOk && value >= 0 && value <= 255;
        }
        if (ok) {
            return QString("%1.%2.%3.0/24").arg(parts[0]).arg(parts[1]).arg(parts[2]);
        }
    }

    return "192.168.1.0/24";
}

QString Dialog::findAdbProgram() const
{
    QStringList potentialPaths;
    potentialPaths << Config::getInstance().getAdbPath()
                   << QString::fromLocal8Bit(qgetenv("QTSCRCPY_ADB_PATH"))
#ifdef Q_OS_WIN32
                   << findRunningAdbPath()
                   << QStandardPaths::findExecutable("adb.exe")
                   << QCoreApplication::applicationDirPath() + "/adb.exe"
#else
                   << QStandardPaths::findExecutable("adb")
                   << QCoreApplication::applicationDirPath() + "/adb"
#endif
                   ;

    for (const QString &path : potentialPaths) {
        QFileInfo fileInfo(path);
        if (!path.isEmpty() && fileInfo.isFile()) {
            return path;
        }
    }

    return "";
}

QStringList Dialog::buildLanHosts(const QString &segment, QString *error) const
{
    auto setError = [error](const QString &message) {
        if (error) {
            *error = message;
        }
    };
    auto parseOctet = [](const QString &text, int *value) {
        bool ok = false;
        int parsed = text.toInt(&ok);
        if (!ok || parsed < 0 || parsed > 255) {
            return false;
        }
        *value = parsed;
        return true;
    };
    auto appendHost = [](QStringList *hosts, QSet<QString> *seen, const QString &host) {
        if (!seen->contains(host)) {
            seen->insert(host);
            hosts->append(host);
        }
    };

    QString input = segment.trimmed();
    if (input.isEmpty()) {
        setError(tr("LAN segment is empty"));
        return {};
    }

    QStringList hosts;
    QSet<QString> seen;
    const int maxHosts = 1024;

    if (input.contains("/")) {
        QStringList cidr = input.split("/");
        if (cidr.size() != 2) {
            setError(tr("Use CIDR format like 192.168.1.0/24"));
            return {};
        }

        bool prefixOk = false;
        int prefix = cidr[1].toInt(&prefixOk);
        QHostAddress address(cidr[0]);
        if (!prefixOk || prefix < 0 || prefix > 32 || address.protocol() != QAbstractSocket::IPv4Protocol) {
            setError(tr("Invalid CIDR segment"));
            return {};
        }

        quint32 ip = address.toIPv4Address();
        quint32 mask = prefix == 0 ? 0 : (0xFFFFFFFFu << (32 - prefix));
        quint32 network = ip & mask;
        quint32 broadcast = network | ~mask;
        quint32 first = prefix >= 31 ? network : network + 1;
        quint32 last = prefix >= 31 ? broadcast : broadcast - 1;
        quint64 count = static_cast<quint64>(last) - first + 1;
        if (count > maxHosts) {
            setError(tr("Too many hosts. Please use /22 or smaller range."));
            return {};
        }

        for (quint32 host = first; host <= last; ++host) {
            appendHost(&hosts, &seen, QHostAddress(host).toString());
            if (host == 0xFFFFFFFFu) {
                break;
            }
        }
        return hosts;
    }

    if (input.endsWith(".*")) {
        input.chop(2);
    }

    QStringList parts = input.split(".");
    if (parts.size() == 3) {
        int a = 0;
        int b = 0;
        int c = 0;
        if (!parseOctet(parts[0], &a) || !parseOctet(parts[1], &b) || !parseOctet(parts[2], &c)) {
            setError(tr("Invalid LAN segment"));
            return {};
        }

        for (int i = 2; i <= 254; ++i) {
            appendHost(&hosts, &seen, QString("%1.%2.%3.%4").arg(a).arg(b).arg(c).arg(i));
        }
        return hosts;
    }

    if (parts.size() == 4 && parts[3].contains("-")) {
        int a = 0;
        int b = 0;
        int c = 0;
        if (!parseOctet(parts[0], &a) || !parseOctet(parts[1], &b) || !parseOctet(parts[2], &c)) {
            setError(tr("Invalid LAN segment"));
            return {};
        }

        QStringList range = parts[3].split("-");
        int first = 0;
        int last = 0;
        if (range.size() != 2 || !parseOctet(range[0], &first) || !parseOctet(range[1], &last) || first > last) {
            setError(tr("Invalid host range"));
            return {};
        }
        if (last - first + 1 > maxHosts) {
            setError(tr("Too many hosts"));
            return {};
        }

        for (int i = first; i <= last; ++i) {
            appendHost(&hosts, &seen, QString("%1.%2.%3.%4").arg(a).arg(b).arg(c).arg(i));
        }
        return hosts;
    }

    QHostAddress address(input);
    if (address.protocol() == QAbstractSocket::IPv4Protocol) {
        hosts << address.toString();
        return hosts;
    }

    setError(tr("Use 192.168.1.0/24, 192.168.1.*, 192.168.1 or a single IP"));
    return {};
}

quint16 Dialog::getWirelessPort() const
{
    QString port = ui->devicePortEdt->currentText().trimmed();
    if (port.isEmpty() && ui->devicePortEdt->lineEdit()) {
        port = ui->devicePortEdt->lineEdit()->placeholderText().trimmed();
    }

    bool ok = false;
    quint32 value = port.toUInt(&ok);
    if (!ok || value == 0 || value > 65535) {
        return 5555;
    }
    return static_cast<quint16>(value);
}

void Dialog::showLanScanDialog()
{
    if (!m_lanScanDialog) {
        m_lanScanDialog = new QDialog(this);
        m_lanScanDialog->setWindowTitle(tr("Scan ADB devices"));
        m_lanScanDialog->resize(520, 360);

        auto mainLayout = new QVBoxLayout(m_lanScanDialog);
        auto inputLayout = new QHBoxLayout();

        m_lanScanSegmentLabel = new QLabel(tr("LAN segment:"), m_lanScanDialog);
        inputLayout->addWidget(m_lanScanSegmentLabel);
        m_lanScanSegmentEdt = new QLineEdit(m_lanScanDialog);
        m_lanScanSegmentEdt->setPlaceholderText("192.168.1.0/24");
        inputLayout->addWidget(m_lanScanSegmentEdt, 1);

        m_lanScanPortLabel = new QLabel(tr("Port:"), m_lanScanDialog);
        inputLayout->addWidget(m_lanScanPortLabel);
        m_lanScanPortEdt = new QLineEdit(m_lanScanDialog);
        m_lanScanPortEdt->setMaximumWidth(72);
        m_lanScanPortEdt->setPlaceholderText("5555");
        inputLayout->addWidget(m_lanScanPortEdt);
        mainLayout->addLayout(inputLayout);

        m_lanScanStatusLabel = new QLabel(tr("Ready"), m_lanScanDialog);
        m_lanScanStatusLabel->setWordWrap(true);
        mainLayout->addWidget(m_lanScanStatusLabel);

        m_lanScanProgress = new QProgressBar(m_lanScanDialog);
        m_lanScanProgress->setRange(0, 1);
        m_lanScanProgress->setValue(0);
        mainLayout->addWidget(m_lanScanProgress);

        m_lanScanResultList = new QListWidget(m_lanScanDialog);
        mainLayout->addWidget(m_lanScanResultList, 1);

        auto buttonLayout = new QHBoxLayout();
        buttonLayout->addStretch();
        m_lanScanStartBtn = new QPushButton(tr("开始扫描"), m_lanScanDialog);
        m_lanScanCloseBtn = new QPushButton(tr("关闭"), m_lanScanDialog);
        buttonLayout->addWidget(m_lanScanStartBtn);
        buttonLayout->addWidget(m_lanScanCloseBtn);
        mainLayout->addLayout(buttonLayout);

        connect(m_lanScanStartBtn, &QPushButton::clicked, this, [this]() {
            startLanScan(m_lanScanSegmentEdt->text());
        });
        connect(m_lanScanCloseBtn, &QPushButton::clicked, this, [this]() {
            if (!m_lanScanRunning) {
                m_lanScanDialog->hide();
            }
        });
    }

    if (!m_lanScanRunning) {
        m_lanScanSegmentEdt->setText(defaultLanSegment());
        m_lanScanPortEdt->setText(QString::number(getWirelessPort()));
    }
    m_lanScanDialog->show();
    m_lanScanDialog->raise();
    m_lanScanDialog->activateWindow();
}

void Dialog::resetLanScanProgress(int maximum)
{
    if (m_lanScanProgress) {
        m_lanScanProgress->setRange(0, qMax(1, maximum));
        m_lanScanProgress->setValue(0);
    }
}

void Dialog::updateLanScanProgress(const QString &status)
{
    if (m_lanScanStatusLabel) {
        m_lanScanStatusLabel->setText(status);
    }
    if (m_lanScanProgress) {
        int value = m_lanScanCheckedHosts + m_lanScanFinishedConnects;
        m_lanScanProgress->setValue(qMin(value, m_lanScanProgress->maximum()));
    }
}

void Dialog::addLanScanResult(const QString &text)
{
    if (!m_lanScanResultList) {
        return;
    }

    m_lanScanResultList->addItem(text);
    m_lanScanResultList->scrollToBottom();
}

void Dialog::setLanScanRunning(bool running)
{
    m_lanScanRunning = running;
    for (auto button : m_scanLanAdbBtns) {
        button->setEnabled(!running);
        button->setText(running ? tr("扫描中") : tr("扫描"));
    }
    if (m_lanScanStartBtn) {
        m_lanScanStartBtn->setEnabled(!running);
        m_lanScanStartBtn->setText(running ? tr("扫描中") : tr("开始扫描"));
    }
    if (m_lanScanCloseBtn) {
        m_lanScanCloseBtn->setEnabled(!running);
    }
    if (m_lanScanDialog) {
        m_lanScanDialog->setWindowFlag(Qt::WindowCloseButtonHint, !running);
        m_lanScanDialog->show();
    }
}

void Dialog::connectNextLanScanHost()
{
    while (!m_lanScanConnectQueue.isEmpty() && m_lanScanAdbProcesses.size() < m_lanScanMaxConcurrent) {
        QString host = m_lanScanConnectQueue.takeFirst();
        QString addr = QString("%1:%2").arg(host).arg(m_lanScanPort);
        QString adbProgram = findAdbProgram();
        if (adbProgram.isEmpty()) {
            finishLanScan();
            return;
        }

        auto process = new QProcess(this);
        process->setProperty("host", host);
        process->setProperty("addr", addr);
        m_lanScanAdbProcesses.insert(process);

        connect(process, static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished),
                this, [this, process](int, QProcess::ExitStatus) {
            if (!m_lanScanAdbProcesses.contains(process)) {
                return;
            }

            QString host = process->property("host").toString();
            QString addr = process->property("addr").toString();
            QString output = QString::fromUtf8(process->readAllStandardOutput());
            output += QString::fromUtf8(process->readAllStandardError());
            bool connected = output.contains("connected to", Qt::CaseInsensitive)
                    || output.contains("already connected", Qt::CaseInsensitive);

            if (connected && !m_lanScanConnectedHosts.contains(addr)) {
                m_lanScanConnectedHosts << addr;
                saveIpHistory(host);
                savePortHistory(m_lanScanPort);
                addLanScanResult(tr("Found: %1").arg(addr));
                outLog(QString("adb device found: %1").arg(addr));
            }

            ++m_lanScanFinishedConnects;
            m_lanScanAdbProcesses.remove(process);
            updateLanScanProgress(tr("Connecting adb: %1/%2, running: %3, found: %4")
                                      .arg(m_lanScanFinishedConnects)
                                      .arg(m_lanScanTotalConnects)
                                      .arg(m_lanScanAdbProcesses.size())
                                      .arg(m_lanScanConnectedHosts.size()));
            process->deleteLater();
            connectNextLanScanHost();
        });
        connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError) {
            if (!m_lanScanAdbProcesses.contains(process)) {
                return;
            }

            ++m_lanScanFinishedConnects;
            m_lanScanAdbProcesses.remove(process);
            updateLanScanProgress(tr("Connecting adb: %1/%2, running: %3, found: %4")
                                      .arg(m_lanScanFinishedConnects)
                                      .arg(m_lanScanTotalConnects)
                                      .arg(m_lanScanAdbProcesses.size())
                                      .arg(m_lanScanConnectedHosts.size()));
            process->deleteLater();
            connectNextLanScanHost();
        });

        QTimer::singleShot(3000, process, [process]() {
            if (process->state() != QProcess::NotRunning) {
                process->kill();
            }
        });

        process->start(adbProgram, QStringList() << "connect" << addr);
    }

    if (m_lanScanConnectQueue.isEmpty() && m_lanScanAdbProcesses.isEmpty()) {
        finishLanScan();
        return;
    }
}

void Dialog::finishLanScan()
{
    for (auto process : m_lanScanAdbProcesses) {
        process->kill();
        process->deleteLater();
    }
    m_lanScanAdbProcesses.clear();

    setLanScanRunning(false);

    if (m_lanScanConnectedHosts.isEmpty()) {
        outLog("LAN adb scan finished: no adb devices found");
        updateLanScanProgress(tr("Finished: no adb devices found"));
    } else {
        outLog(QString("LAN adb scan finished: %1 device(s)").arg(m_lanScanConnectedHosts.size()));
        updateLanScanProgress(tr("Finished: %1 device(s) found").arg(m_lanScanConnectedHosts.size()));
        ui->deviceIpEdt->setCurrentText(m_lanScanConnectedHosts.first().split(":").first());
        ui->devicePortEdt->setCurrentText(m_lanScanPort);
    }

    on_updateDevice_clicked();
}
