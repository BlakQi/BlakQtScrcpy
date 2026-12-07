#pragma once

#include <QDialog>
#include <QMetaObject>
#include <QPointer>
#include <QString>

class QFileDialog;
class QLabel;
class QLineEdit;
class QPushButton;

class ScreenshotDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ScreenshotDialog(QWidget *parent, const QString &serial);

private:
    void browseDirectory();
    void takeScreenshot();

    QString m_serial;
    QString m_pendingFilePath;
    QLineEdit *m_directoryEdit = nullptr;
    QLineEdit *m_nameEdit = nullptr;
    QLabel *m_statusLabel = nullptr;
    QPushButton *m_captureButton = nullptr;
    QPointer<QFileDialog> m_directoryDialog;
    QMetaObject::Connection m_screenshotConnection;
};
