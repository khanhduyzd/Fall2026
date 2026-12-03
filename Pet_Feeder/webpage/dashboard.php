<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>Smart Pet Feeding Dashboard</title>
  <script src="https://cdn.jsdelivr.net/npm/chart.js"></script>
  <style>
    :root { color-scheme: light; font-family: Arial, sans-serif; }
    body { margin: 0; background: #f3f6fa; color: #17202a; }
    main { max-width: 1100px; margin: auto; padding: 24px; }
    h1 { margin-top: 0; }
    .stats { display: grid; grid-template-columns: repeat(4, 1fr); gap: 12px; }
    .card, .chart-card { background: white; border-radius: 12px; padding: 16px; box-shadow: 0 2px 8px #0001; }
    .label { color: #52616b; font-size: 0.9rem; }
    .value { font-size: 1.7rem; font-weight: bold; margin-top: 8px; }
    .charts { display: grid; grid-template-columns: 1fr 1fr; gap: 16px; margin-top: 16px; }
    .chart-wrap { height: 330px; }
    button { padding: 10px 16px; border: 0; border-radius: 8px; background: #1769aa; color: white; cursor: pointer; }
    #status { margin: 14px 0; color: #52616b; }
    @media (max-width: 800px) { .stats, .charts { grid-template-columns: 1fr 1fr; } }
    @media (max-width: 520px) { .stats, .charts { grid-template-columns: 1fr; } }
  </style>
</head>
<body>
<main>
  <h1>Smart Pet Feeding Dashboard</h1>
  <button id="refreshButton">Refresh data</button>
  <button id="analyzeButton">Analyze with Gemini</button>
  <div id="status">Loading...</div>

  <div class="card" style="margin: 16px 0;">
    <h2>Gemini AI Analysis</h2>
    <div id="analysis">Press the button to compare the latest eating event with recent history.</div>
  </div>

  <section class="stats">
    <div class="card"><div class="label">Total Consumption Today</div><div class="value" id="todayFood">--</div></div>
    <div class="card"><div class="label">Consumption Speed Today</div><div class="value" id="todaySpeed">--</div></div>
    <div class="card"><div class="label">Average Daily Consumption (7 days)</div><div class="value" id="averageDaily">--</div></div>
    <div class="card"><div class="label">Average Consumption Speed (7 days)</div><div class="value" id="averageSpeed">--</div></div>
  </section>

  <section class="charts">
    <div class="chart-card">
      <h2>Food Consumed Over Time</h2>
      <div class="chart-wrap"><canvas id="foodChart"></canvas></div>
    </div>
    <div class="chart-card">
      <h2>Feeding Duration Over Time</h2>
      <div class="chart-wrap"><canvas id="durationChart"></canvas></div>
    </div>
  </section>
</main>

<script>
let foodChart;
let durationChart;

function makeCharts(events) {
  const labels = events.map(e => e.time);
  const food = events.map(e => e.ate_g);
  const duration = events.map(e => e.duration_s);

  if (foodChart) foodChart.destroy();
  if (durationChart) durationChart.destroy();

  foodChart = new Chart(document.getElementById('foodChart'), {
    type: 'bar',
    data: { labels, datasets: [{ label: 'Food consumed (g)', data: food, backgroundColor: '#38a169' }] },
    options: { responsive: true, maintainAspectRatio: false, scales: { y: { beginAtZero: true, title: { display: true, text: 'Grams' } }, x: { title: { display: true, text: 'Time of day' } } } }
  });

  durationChart = new Chart(document.getElementById('durationChart'), {
    type: 'bar',
    data: { labels, datasets: [{ label: 'Feeding duration (sec)', data: duration, backgroundColor: '#3182ce' }] },
    options: { responsive: true, maintainAspectRatio: false, scales: { y: { beginAtZero: true, title: { display: true, text: 'Seconds' } }, x: { title: { display: true, text: 'Time of day' } } } }
  });
}

async function loadData() {
  try {
    const response = await fetch('events_api.php?time=' + Date.now());
    const data = await response.json();
    if (!data.success) throw new Error('API returned an error');

    document.getElementById('todayFood').textContent = data.stats.today_food_g.toFixed(2) + ' g';
    document.getElementById('todaySpeed').textContent = data.stats.today_speed_g_s.toFixed(3) + ' g/sec';
    document.getElementById('averageDaily').textContent = data.stats.average_daily_g.toFixed(2) + ' g/day';
    document.getElementById('averageSpeed').textContent = data.stats.average_speed_g_s.toFixed(3) + ' g/sec';

    makeCharts(data.events);
    document.getElementById('status').textContent = 'Updated: ' + new Date().toLocaleTimeString();
  } catch (error) {
    document.getElementById('status').textContent = 'Could not load feeding data.';
    console.error(error);
  }
}

document.getElementById('analyzeButton').addEventListener('click', async () => {
  const output = document.getElementById('analysis');
  const button = document.getElementById('analyzeButton');

  button.disabled = true;
  output.textContent = 'Analyzing...';

  try {
    const response = await fetch('analyze.php', {
      method: 'POST'
    });

    const rawText = await response.text();
    const data = JSON.parse(rawText);

    if (!data.success) {
      output.textContent =
        data.error + '\n\nDetails: ' +
        (data.details || 'No details returned.');
      return;
    }

    output.textContent = data.analysis;

  } catch (error) {
    output.textContent =
      'The server did not return valid JSON.\n\n' + error.message;
  } finally {
    button.disabled = false;
  }
});

loadData();
setInterval(loadData, 60000);
</script>
</body>
</html>
