#include "irrigationpublisher.h"

#include "../mqtt/mqttclient.h"

namespace PlantCare {

MqttIrrigationPublisher::MqttIrrigationPublisher(MqttClient *client, QObject *parent)
    : IrrigationCommandPublisher(parent)
    , m_client(client)
{
}

bool MqttIrrigationPublisher::isConnected() const
{
    return m_client != nullptr && m_client->isConnected();
}

qint32 MqttIrrigationPublisher::publishCommand(const QString &topic, const QByteArray &payload,
                                               quint8 qos)
{
    if (m_client == nullptr) {
        return -1;
    }
    // QoS 1 and no retain: commands are transient downlink requests and must be
    // delivered at least once to the subscribed simulated device.
    return m_client->publish(topic, payload, qos, false);
}

} // namespace PlantCare
