const express = require('express');
const mongoose = require('mongoose');
const cors = require('cors');
const path = require('path');

const PORT = process.env.PORT || 3000;
const MONGO_URI = process.env.MONGO_URI || 'mongodb://127.0.0.1:27017/iot_monitor';
const API_KEY = process.env.API_KEY || 'change-me';

// alert thresholds
const LIMITS = { soilMin: 30, tempMax: 40, tempMin: 10, humMax: 90, gasMax: 2000 };

const Reading = mongoose.model('Reading', new mongoose.Schema({
  deviceId: { type: String, required: true, index: true },
  temperature: Number,
  humidity: Number,
  soilMoisture: Number,
  gasRaw: Number,
  alerts: [String],
  createdAt: { type: Date, default: Date.now, index: true }
}));

function evaluate(r) {
  const a = [];
  if (r.soilMoisture < LIMITS.soilMin) a.push('Soil moisture low - irrigation needed');
  if (r.temperature > LIMITS.tempMax) a.push('Temperature too high');
  if (r.temperature < LIMITS.tempMin) a.push('Temperature too low');
  if (r.humidity > LIMITS.humMax) a.push('Humidity too high');
  if (r.gasRaw > LIMITS.gasMax) a.push('GAS LEAK DETECTED');
  return a;
}

const app = express();
app.use(cors());
app.use(express.json());
app.use(express.static(path.join(__dirname, 'public')));

// ESP32 -> server
app.post('/api/readings', async (req, res) => {
  if (req.headers['x-api-key'] !== API_KEY) return res.status(401).json({ error: 'unauthorized' });
  const { deviceId, temperature, humidity, soilMoisture, gasRaw } = req.body;
  if (!deviceId || [temperature, humidity, soilMoisture, gasRaw].some(v => typeof v !== 'number'))
    return res.status(400).json({ error: 'invalid payload' });
  const doc = await Reading.create({ deviceId, temperature, humidity, soilMoisture, gasRaw,
    alerts: evaluate({ temperature, humidity, soilMoisture, gasRaw }) });
  res.status(201).json(doc);
});

// latest reading
app.get('/api/readings/latest', async (req, res) => {
  const doc = await Reading.findOne().sort({ createdAt: -1 });
  res.json(doc);
});

// history (oldest -> newest)
app.get('/api/readings', async (req, res) => {
  const limit = Math.min(parseInt(req.query.limit) || 50, 500);
  const docs = await Reading.find().sort({ createdAt: -1 }).limit(limit);
  res.json(docs.reverse());
});

mongoose.connect(MONGO_URI).then(() => {
  app.listen(PORT, '0.0.0.0', () => console.log(`Server running on http://localhost:${PORT}`));
}).catch(e => { console.error('MongoDB error:', e.message); process.exit(1); });
