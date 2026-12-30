const json = (data, status = 200, origin = '*') => new Response(JSON.stringify(data), {
  status,
  headers: {
    'content-type': 'application/json; charset=utf-8',
    'access-control-allow-origin': origin,
    'access-control-allow-headers': 'Content-Type, Authorization',
    'access-control-allow-methods': 'GET, POST, OPTIONS'
  }
});

const number = (value) => typeof value === 'number' && Number.isFinite(value);
const csvCell = (value) => `"${String(value ?? '').replaceAll('"', '""')}"`;

function localTime(value, timeZone) {
  const date = new Date(value);
  if (Number.isNaN(date.getTime())) return value;
  try {
    const parts = new Intl.DateTimeFormat('sv-SE', {
      timeZone: timeZone || 'UTC',
      year: 'numeric', month: '2-digit', day: '2-digit',
      hour: '2-digit', minute: '2-digit', second: '2-digit',
      hourCycle: 'h23', timeZoneName: 'longOffset'
    }).formatToParts(date).reduce((result, part) => {
      result[part.type] = part.value;
      return result;
    }, {});
    return `${parts.year}-${parts.month}-${parts.day} ${parts.hour}:${parts.minute}:${parts.second} ${parts.timeZoneName || 'GMT'}`;
  } catch (_) {
    return value;
  }
}

function cors(request, env) {
  const requested = request.headers.get('Origin');
  if (env.ALLOWED_ORIGIN === '*') return '*';
  return requested === env.ALLOWED_ORIGIN ? requested : env.ALLOWED_ORIGIN;
}

function validReading(body) {
  return body && typeof body === 'object'
    && typeof body.device_id === 'string' && body.device_id.length <= 80
    && number(body.temp) && body.temp >= -50 && body.temp <= 100
    && number(body.humi) && body.humi >= 0 && body.humi <= 100
    && number(body.light) && body.light >= 0 && body.light <= 100
    && number(body.pm25) && body.pm25 >= 0 && body.pm25 <= 1000;
}

export default {
  async fetch(request, env) {
    const origin = cors(request, env);
    if (request.method === 'OPTIONS') return new Response(null, { status: 204, headers: {
      'access-control-allow-origin': origin,
      'access-control-allow-headers': 'Content-Type, Authorization',
      'access-control-allow-methods': 'GET, POST, OPTIONS'
    }});

    const url = new URL(request.url);
    try {
      if (url.pathname === '/api/health' && request.method === 'GET') {
        return json({ ok: true, service: '8735-energy-api' }, 200, origin);
      }

      if (url.pathname === '/api/telemetry' && request.method === 'POST') {
        const auth = request.headers.get('Authorization') || '';
        if (!env.INGEST_TOKEN || auth !== `Bearer ${env.INGEST_TOKEN}`) {
          return json({ error: 'unauthorized' }, 401, origin);
        }
        const body = await request.json();
        if (!validReading(body)) return json({ error: 'invalid telemetry payload' }, 400, origin);
        const recordedAt = typeof body.timestamp === 'string' && !Number.isNaN(Date.parse(body.timestamp))
          ? new Date(body.timestamp).toISOString() : new Date().toISOString();
        await env.DB.prepare(`INSERT INTO sensor_readings
          (device_id, recorded_at, temp, humi, light, pm25)
          VALUES (?, ?, ?, ?, ?, ?)`)
          .bind(body.device_id, recordedAt, body.temp, body.humi, body.light, body.pm25)
          .run();
        return json({ ok: true, recorded_at: recordedAt }, 201, origin);
      }

      if (url.pathname === '/api/latest' && request.method === 'GET') {
        const deviceId = url.searchParams.get('device_id') || 'hub8735-01';
        const row = await env.DB.prepare(`SELECT * FROM sensor_readings
          WHERE device_id = ? ORDER BY recorded_at DESC LIMIT 1`).bind(deviceId).first();
        return json(row || null, 200, origin);
      }

      if ((url.pathname === '/api/history' || url.pathname === '/api/history.csv') && request.method === 'GET') {
        const deviceId = url.searchParams.get('device_id') || 'hub8735-01';
        const hours = Math.min(Math.max(Number(url.searchParams.get('hours') || 24), 1), 8760);
        const limit = Math.min(Math.max(Number(url.searchParams.get('limit') || 500), 1), 10000);
        const from = url.searchParams.get('from');
        const to = url.searchParams.get('to');
        const since = from && !Number.isNaN(Date.parse(from))
          ? new Date(from).toISOString() : new Date(Date.now() - hours * 3600 * 1000).toISOString();
        const until = to && !Number.isNaN(Date.parse(to)) ? new Date(to).toISOString() : new Date().toISOString();
        const result = await env.DB.prepare(`SELECT * FROM sensor_readings
          WHERE device_id = ? AND recorded_at >= ? AND recorded_at <= ?
          ORDER BY recorded_at ASC LIMIT ?`).bind(deviceId, since, until, limit).all();
        if (url.pathname === '/api/history.csv') {
          const rows = result.results || [];
          const timeZone = url.searchParams.get('timezone') || 'UTC';
          const lines = [
            ['id', 'device_id', 'recorded_at_local', 'temp', 'humi', 'light', 'pm25'].map(csvCell).join(','),
            ...rows.map((row) => [row.id, row.device_id, localTime(row.recorded_at, timeZone), row.temp, row.humi, row.light, row.pm25].map(csvCell).join(','))
          ];
          return new Response(`\uFEFF${lines.join('\r\n')}\r\n`, { status: 200, headers: {
            'content-type': 'text/csv; charset=utf-8',
            'content-disposition': `attachment; filename="sensor_${deviceId}.csv"`,
            'access-control-allow-origin': origin
          }});
        }
        return json({ device_id: deviceId, from: since, to: until, hours, readings: result.results || [] }, 200, origin);
      }

      return json({ error: 'not found' }, 404, origin);
    } catch (error) {
      return json({ error: 'internal error' }, 500, origin);
    }
  }
};
