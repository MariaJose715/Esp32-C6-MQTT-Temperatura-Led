from flask import Flask, render_template_string, request, jsonify
import paho.mqtt.client as mqtt
import json
import threading
import logging
import time

app = Flask(__name__)
log = logging.getLogger('werkzeug')
log.setLevel(logging.ERROR)

# --- Configuración MQTT ---
MQTT_BROKER = "192.168.10.17"
MQTT_PORT = 1883
TOPIC_SENSOR = "iot/sensor"
TOPIC_CONTROL = "iot/control"

latest_sensor_data = {"temperature": 0}
sensor_lock = threading.Lock()

def on_connect(client, userdata, flags, reason_code, properties=None):
    app.logger.info('MQTT conectado, reason_code=%s', reason_code)
    client.subscribe(TOPIC_SENSOR, qos=0)

def on_message(client, userdata, msg):
    global latest_sensor_data
    try:
        data = json.loads(msg.payload.decode())
        with sensor_lock:
            latest_sensor_data = data
    except Exception as ex:
        app.logger.warning('MQTT on_message parse failed: %s', ex)

mqtt_client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)
mqtt_client.on_connect = on_connect
mqtt_client.on_message = on_message

# --- Frontend Refinado ---
HTML_TEMPLATE = '''
<!DOCTYPE html>
<html lang="es">
<head>
    <meta charset="UTF-8">
    <title>IoT Engineering Dashboard</title>
    <script src="https://cdn.jsdelivr.net/npm/chart.js"></script>
    <script src="https://cdn.jsdelivr.net/npm/@jaames/iro@5"></script>
    <style>
        :root {
            --bg: #0d1117; --card: #161b22; --text: #c9d1d9;
            --accent: #58a6ff; --border: #30363d;
        }
        body { 
            font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
            background: var(--bg); color: var(--text); margin: 0; padding: 20px;
            display: flex; justify-content: center;
        }
        .container { max-width: 1100px; width: 100%; }
        
        /* Layout: Gráfica grande (2fr) y Control pequeño (1fr) */
        .dashboard-grid { display: grid; grid-template-columns: 2fr 320px; gap: 20px; }
        
        .card { 
            background: var(--card); border: 1px solid var(--border);
            border-radius: 10px; padding: 18px; display: flex; flex-direction: column;
        }
        
        h3 { margin: 0 0 15px 0; font-size: 0.85rem; text-transform: uppercase; color: var(--accent); letter-spacing: 1px; }

        /* Monitor de Temperatura */
        .temp-monitor { display: flex; align-items: center; justify-content: space-between; margin-bottom: 5px; }
        .temp-badge { 
            background: #000; color: #39ff14; font-family: 'Courier New', monospace;
            padding: 8px 15px; border-radius: 1px; border: 1px solid #333; font-size: 1.0rem; font-weight: bold;
        }

        /* Botones bajo la gráfica */
        .btn-row { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; margin-top: 15px; }
        .btn { padding: 10px; border: none; border-radius: 6px; cursor: pointer; font-weight: bold; color: white; transition: 0.2s; }
        .btn-on { background: #238636; }
        .btn-off { background: #da3633; }
        .btn:hover { opacity: 0.8; }

        /* Panel LED compacto */
        .led-panel { display: flex; flex-direction: column; align-items: center; gap: 12px; }
        #picker { margin: 5px 0; }
        .preview { 
            width: 100%; height: 35px; border-radius: 4px; border: 1px solid var(--border);
            display: flex; align-items: center; justify-content: center; font-size: 0.8rem; font-weight: bold;
        }
        .slider-box { width: 100%; font-size: 0.8rem; }
        input[type="range"] { width: 100%; accent-color: var(--accent); cursor: pointer; }
    </style>
</head>
<body>
    <div class="container">
        <div class="dashboard-grid">
            
            <div class="card">
                <div class="temp-monitor">
                    <h3>Sensing Capability (MQTT SUB:iot/sensor)</h3>
                </div>
                <div class="temp-badge"><span id="temp-val">--.-</span>°C</div>
                <div style="flex-grow: 1;">
                    <canvas id="tempChart"></canvas>
                </div>
                <h4>Actuating Capability (MQTT PUB:iot/sensor)</h4>
                <div class="btn-row">
                    <button class="btn btn-on" onclick="action(1)">POWER ON</button>
                    <button class="btn btn-off" onclick="action(0)">POWER OFF</button>
                </div>
            </div>

            <div class="card">
                <h3>CONTROL LED</h3>
                <div class="led-panel">
                    <div id="picker"></div>
                        <label>COLOR</label>
                    <div class="preview" id="preview">#FFFFFF</div>
                    
                    <div class="slider-box">
                        <label>Intensity: <span id="b-num">255</span></label>
                        <input type="range" id="bright" min="0" max="255" value="255" oninput="updateUI()" onchange="send()">
                    </div>
                    <p style="font-size: 0.7rem; opacity: 0.5; margin: 0;">PWM Resolution: 8-bit</p>
                </div>
            </div>

        </div>
    </div>

    <script>
        // --- Color Picker Compacto ---
        var colorPicker = new iro.ColorPicker("#picker", {
            width: 170, // Círculo más pequeño
            layout: [{ component: iro.ui.Wheel }]
        });

        colorPicker.on(['color:init', 'color:change'], function(color) {
            const p = document.getElementById('preview');
            p.style.backgroundColor = color.hexString;
            p.innerText = color.hexString.toUpperCase();
            p.style.color = color.index > 0.5 ? '#000' : '#fff';
        });
        colorPicker.on('input:end', send);

        // --- Gráfica con Hora Exacta ---
        const ctx = document.getElementById('tempChart').getContext('2d');
        const chart = new Chart(ctx, {
            type: 'line',
            data: {
                labels: [],
                datasets: [{
                    label: 'Temp', borderColor: '#58a6ff', backgroundColor: 'rgba(88, 166, 255, 0.1)',
                    data: [], fill: true, tension: 0.4, pointRadius: 2
                }]
            },
            options: {
                responsive: true,
                maintainAspectRatio: false,
                scales: {
                    y: { min: 10, max: 35, grid: { color: '#30363d' }, ticks: { color: '#8b949e' } },
                    x: { grid: { display: false }, ticks: { color: '#8b949e', maxRotation: 45, minRotation: 45 } }
                },
                plugins: { legend: { display: false } }
            }
        });

        // --- Lógica de Comunicación ---
        function updateUI() { document.getElementById('b-num').innerText = document.getElementById('bright').value; }

        function action(s) {
            if(s) { colorPicker.color.set("#fff"); document.getElementById('bright').value = 255; }
            else { document.getElementById('bright').value = 0; }
            updateUI(); send();
        }

        function send() {
            const rgb = colorPicker.color.rgb;
            fetch('/api/control', {
                method: 'POST',
                headers: {'Content-Type': 'application/json'},
                body: JSON.stringify({ r: rgb.r, g: rgb.g, b: rgb.b, brightness: parseInt(document.getElementById('bright').value) })
            });
        }

        setInterval(() => {
            fetch('/api/sensor').then(res => res.json()).then(data => {
                if(data.temperature !== undefined) {
                    document.getElementById('temp-val').innerText = data.temperature.toFixed(1);
                    
                    // Hora exacta para el eje X
                    const now = new Date();
                    const timeStr = now.getHours().toString().padStart(2, '0') + ":" + 
                                    now.getMinutes().toString().padStart(2, '0') + ":" + 
                                    now.getSeconds().toString().padStart(2, '0');

                    chart.data.labels.push(timeStr);
                    chart.data.datasets[0].data.push(data.temperature);
                    if(chart.data.labels.length > 12) { chart.data.labels.shift(); chart.data.datasets[0].data.shift(); }
                    chart.update('none');
                }
            });
        }, 1500);
    </script>
</body>
</html>
'''

# --- Flask Routes (Misma lógica MQTT) ---
@app.route('/')
def index(): return render_template_string(HTML_TEMPLATE, broker=MQTT_BROKER, port=MQTT_PORT)

@app.route('/api/sensor')
def api_sensor():
    with sensor_lock: return jsonify(latest_sensor_data)

@app.route('/api/control', methods=['POST'])
def api_control():
    if not mqtt_client.is_connected():
        return jsonify({'status': 'error', 'error': 'MQTT disconnected'}), 503

    payload = json.dumps(request.get_json(force=True, silent=True) or {})
    result = mqtt_client.publish(TOPIC_CONTROL, payload, qos=1)
    status = 'ok' if getattr(result, 'rc', mqtt.MQTT_ERR_SUCCESS) == mqtt.MQTT_ERR_SUCCESS else 'error'
    return jsonify({'status': status})


def start_mqtt_client():
    def _reconnect_loop():
        while True:
            try:
                mqtt_client.connect(MQTT_BROKER, MQTT_PORT, keepalive=60)
                app.logger.info('MQTT conectado a %s:%s', MQTT_BROKER, MQTT_PORT)
                break
            except Exception as ex:
                app.logger.warning('Error conectando MQTT (%s), reintentando en 5s', ex)
                time.sleep(5)

    threading.Thread(target=_reconnect_loop, daemon=True).start()
    mqtt_client.loop_start()


if __name__ == '__main__':
    start_mqtt_client()
    app.run(host='0.0.0.0', port=5000)