#ifndef DIALOG_H
#define DIALOG_H

#include <QWidget>
#include <QPointer>
#include <QMessageBox>
#include <QMenu>
#include <QSystemTrayIcon>
#include <QListWidget>
#include <QTimer>
#include <QSet>


#include "adbprocess.h"
#include "../QtScrcpyCore/include/QtScrcpyCore.h"
#include "audio/audiooutput.h"

namespace Ui
{
    class Widget;
}

class QYUVOpenGLWidget;
class QDialog;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QProcess;
class QPushButton;
class Dialog : public QWidget
{
    Q_OBJECT

public:
    explicit Dialog(QWidget *parent = 0);
    ~Dialog();

    void outLog(const QString &log, bool newLine = true);
    bool filterLog(const QString &log);
    void getIPbyIp();

private slots:
    void onDeviceConnected(bool success, const QString& serial, const QString& deviceName, const QSize& size);
    void onDeviceDisconnected(QString serial);

    void on_updateDevice_clicked();
    void on_startServerBtn_clicked();
    void on_stopServerBtn_clicked();
    void on_wirelessConnectBtn_clicked();
    void on_startAdbdBtn_clicked();
    void on_getIPBtn_clicked();
    void on_wirelessDisConnectBtn_clicked();
    void on_selectRecordPathBtn_clicked();
    void on_recordPathEdt_textChanged(const QString &arg1);
    void on_adbCommandBtn_clicked();
    void on_stopAdbBtn_clicked();
    void on_clearOut_clicked();
    void on_stopAllServerBtn_clicked();
    void on_disconnectAllBtn_clicked();
    void on_refreshGameScriptBtn_clicked();
    void on_applyScriptBtn_clicked();
    void on_recordScreenCheck_clicked(bool checked);
    void on_usbConnectBtn_clicked();
    void on_wifiConnectBtn_clicked();
    void on_connectedPhoneList_itemDoubleClicked(QListWidgetItem *item);
    void on_updateNameBtn_clicked();
    void on_useSingleModeCheck_clicked();
    void on_serialBox_currentIndexChanged(const QString &arg1);

    void on_startAudioBtn_clicked();

    void on_stopAudioBtn_clicked();

    void on_installSndcpyBtn_clicked();

    void on_autoUpdatecheckBox_toggled(bool checked);

    void on_scanLanAdbBtn_clicked();

    void showIpEditMenu(const QPoint &pos);

private:
    bool checkAdbRun();
    void initUI();
    void updateBootConfig(bool toView = true);
    void execAdbCmd();
    void delayMs(int ms);
    QString getGameScript(const QString &fileName);
    void slotActivated(QSystemTrayIcon::ActivationReason reason);
    int findDeviceFromeSerialBox(bool wifi);
    quint32 getBitRate();
    const QString &getServerPath();
    void loadIpHistory();
    void saveIpHistory(const QString &ip);
    void loadPortHistory();
    void savePortHistory(const QString &port);

    void showPortEditMenu(const QPoint &pos);
    QString defaultLanSegment() const;
    QString findAdbProgram() const;
    QStringList buildLanHosts(const QString &segment, QString *error) const;
    quint16 getWirelessPort() const;
    void showLanScanDialog();
    void startLanScan(const QString &segment);
    void resetLanScanProgress(int maximum);
    void updateLanScanProgress(const QString &status);
    void addLanScanResult(const QString &text);
    void setLanScanRunning(bool running);
    void connectNextLanScanHost();
    void finishLanScan();
    void disconnectNextQueuedDevice();

protected:
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void closeEvent(QCloseEvent *event);

private:
    Ui::Widget *ui;
    qsc::AdbProcess m_adb;
    QSystemTrayIcon *m_hideIcon;
    QMenu *m_menu;
    QAction *m_showWindow;
    QAction *m_quit;
    AudioOutput m_audioOutput;
    QTimer m_autoUpdatetimer;
    QList<QPushButton*> m_scanLanAdbBtns;
    QDialog *m_lanScanDialog = nullptr;
    QLabel *m_lanScanSegmentLabel = nullptr;
    QLabel *m_lanScanPortLabel = nullptr;
    QLineEdit *m_lanScanSegmentEdt = nullptr;
    QLineEdit *m_lanScanPortEdt = nullptr;
    QLabel *m_lanScanStatusLabel = nullptr;
    QProgressBar *m_lanScanProgress = nullptr;
    QListWidget *m_lanScanResultList = nullptr;
    QPushButton *m_lanScanStartBtn = nullptr;
    QPushButton *m_lanScanCloseBtn = nullptr;
    QStringList m_lanScanConnectQueue;
    QStringList m_lanScanConnectedHosts;
    QStringList m_disconnectAllQueue;
    QString m_lanScanPort;
    QSet<QProcess*> m_lanScanAdbProcesses;
    int m_lanScanMaxConcurrent = 32;
    int m_lanScanTotalHosts = 0;
    int m_lanScanCheckedHosts = 0;
    int m_lanScanTotalConnects = 0;
    int m_lanScanFinishedConnects = 0;
    bool m_lanScanRunning = false;
    bool m_disconnectAllRunning = false;
};

#endif // DIALOG_H
