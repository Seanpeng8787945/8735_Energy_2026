import mqtt from 'mqtt';

const {
  MQTT_URL = 'wss://mqttgo.io:8084/mqtt',
  MQTT_TOPIC = 'eric1030/class305/data',
  MQTT_USERNAME,
  MQTT_PASSWORD,
  DEVICE_ID = 'hub8735-01',
  WORKER_INGEST_URL,
  INGEST_TOKEN
} = process.env;

if (!WORKER_INGEST_URL || !INGEST_TOKEN) throw new Error('WORKER_INGEST_URL and INGEST_TOKEN are required');

const valid = (d) => d && ['temp', 'humi', 'light', 'pm25'].every((k) => Number.isFinite(Number(d[k])));
const client = mqtt.connect(MQTT_URL, {
  username: MQTT_USERNAME,
  password: MQTT_PASSWORD,
  reconnectPeriod: 3000,
  connectTimeout: 10000,
  clean: true
});

client.on('connect', () => { console.log(`MQTT connected; subscribing to ${MQTT_TOPIC}`); client.subscribe(MQTT_TOPIC); });
client.on('reconnect', () => console.log('MQTT reconnecting'));
client.on('error', (error) => console.error('MQTT error:', error.message));
client.on('message', async (_topic, payload) => {
  try {
    const source = JSON.parse(payload.toString());
    if (!valid(source)) throw new Error('invalid sensor payload');
    const body = {
      device_id: DEVICE_ID,
      timestamp: new Date().toISOString(),
      temp: Number(source.temp), humi: Number(source.humi),
      light: Number(source.light), pm25: Number(source.pm25)
    };
    const response = await fetch(WORKER_INGEST_URL, {
      method: 'POST',
      headers: { 'content-type': 'application/json', authorization: `Bearer ${INGEST_TOKEN}` },
      body: JSON.stringify(body)
    });
    if (!response.ok) console.error('Worker rejected telemetry:', response.status, await response.text());
    else console.log('stored', body);
  } catch (error) { console.error('message error:', error.message); }
});
