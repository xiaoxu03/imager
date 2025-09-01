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
#include <QVector>
#include <QImage>
#include <QSlider>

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
    void setRed(int position);
    void setGreen(int position);
    void setBlue(int position);

private:
    Ui::Imager *ui;
    QBluetoothDeviceDiscoveryAgent *discoveryAgent;
    QImage *img;
    int x, y;
    QVector<quint8> cache;
    const QVector<quint8> header = {0xFF};
};
#endif // IMAGER_H
