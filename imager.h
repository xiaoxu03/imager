#ifndef IMAGER_H
#define IMAGER_H

#include <QMainWindow>
#include <QBluetoothDeviceDiscoveryAgent>
#include <QBluetoothDeviceInfo>
#include <QBluetoothLocalDevice>
#include <QLowEnergyController>
#include <QBluetoothUuid>
#include <QMessageBox>
#include <QTimer>
#include <QListWidgetItem>
#include <QImage>

#define     IMAGE_WIDTH     188
#define     IMAGE_HEIGHT    120

QT_BEGIN_NAMESPACE
namespace Ui {
class Imager;
}
QT_END_NAMESPACE

class Imager : public QMainWindow
{
    Q_OBJECT

public:
    Imager(QWidget *parent = nullptr);
    ~Imager();

private slots:
    void scanButtonClicked();
    void deviceDiscovered(const QBluetoothDeviceInfo &info);
    void scanFinished();
    void connectToDevice(QListWidgetItem *item);

private:
    Ui::Imager *ui;
    QBluetoothDeviceDiscoveryAgent *discoveryAgent;
    QImage *img;
    int x, y;
    int previous;
};

QVector<quint16> bytesToUint16(const QByteArray &data, bool bigEndian = true);
#endif // IMAGER_H
