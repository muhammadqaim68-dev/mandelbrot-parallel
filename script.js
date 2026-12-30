// --- Mandelbrot Engine ---

function computePixel(cr, ci, maxIter) {
  let zr = 0, zi = 0, iter = 0;
  while (zr * zr + zi * zi <= 4 && iter < maxIter) {
    const t = zr * zr - zi * zi + cr;
    zi = 2 * zr * zi + ci;
    zr = t;
    iter++;
  }
  return iter;
}

function colorize(iter, maxIter) {
  if (iter === maxIter) return [0, 0, 0];
  const t = iter / maxIter;
  return [
    Math.floor(9 * (1 - t) * t * t * t * 255),
    Math.floor(15 * (1 - t) * (1 - t) * t * t * 255),
    Math.floor(8.5 * (1 - t) * (1 - t) * (1 - t) * t * 255)
  ];
}

// --- Global Viewport State ---
let viewport = { xMin: -2.5, xMax: 1.0, yMin: -1.25, yMax: 1.25 };

function renderMandelbrot(canvas, w, h, maxIter, xMin = viewport.xMin, xMax = viewport.xMax, yMin = viewport.yMin, yMax = viewport.yMax) {
  canvas.width = w;
  canvas.height = h;
  const ctx = canvas.getContext('2d');
  const img = ctx.createImageData(w, h);
  const d = img.data;
  for (let y = 0; y < h; y++) {
    const ci = yMin + y * (yMax - yMin) / h;
    for (let x = 0; x < w; x++) {
      const cr = xMin + x * (xMax - xMin) / w;
      const [r, g, b] = colorize(computePixel(cr, ci, maxIter), maxIter);
      const i = (y * w + x) * 4;
      d[i] = r; d[i + 1] = g; d[i + 2] = b; d[i + 3] = 255;
    }
  }
  ctx.putImageData(img, 0, 0);
}

function handleCanvasClick(event) {
  const canvas = event.target;
  const rect = canvas.getBoundingClientRect();
  const x = event.clientX - rect.left;
  const y = event.clientY - rect.top;

  const clickR = viewport.xMin + (x / canvas.width) * (viewport.xMax - viewport.xMin);
  const clickI = viewport.yMin + (y / canvas.height) * (viewport.yMax - viewport.yMin);

  const zoomFactor = 0.5;
  const newWidth = (viewport.xMax - viewport.xMin) * zoomFactor;
  const newHeight = (viewport.yMax - viewport.yMin) * zoomFactor;

  viewport.xMin = clickR - newWidth / 2;
  viewport.xMax = clickR + newWidth / 2;
  viewport.yMin = clickI - newHeight / 2;
  viewport.yMax = clickI + newHeight / 2;

  const maxIter = parseInt($('max-iter').value) || 1000;
  logConsole(`Zooming to: ${clickR.toFixed(4)}, ${clickI.toFixed(4)}`);
  renderMandelbrot(canvas, canvas.width, canvas.height, maxIter);
}

function resetViewport() {
  viewport = { xMin: -2.5, xMax: 1.0, yMin: -1.25, yMax: 1.25 };
  const canvas = $('main-canvas');
  const maxIter = parseInt($('max-iter').value) || 1000;
  logConsole("Viewport reset to default.");
  renderMandelbrot(canvas, canvas.width, canvas.height, maxIter);
}

// --- Simulation Logic ---

function simulateTiming(method, res, maxIter, threads) {
  const base = (res * res * maxIter) / 1e9;
  const serialTime = base * 3.2 + 0.08;
  if (method === 'serial') return serialTime;
  
  const P = 0.95; // Fixed Parallel Fraction since slider was removed
  const eff = 1 / ((1 - P) + P / threads);
  const noise = 0.96 + Math.random() * 0.06;
  
  if (method === 'pthread') return serialTime / (eff * 0.92) * noise;
  if (method === 'openmp') return serialTime / (eff * 0.96) * noise;
  return serialTime;
}

// --- Charting ---

let timeChart, speedupChart;

const chartDefaults = {
  responsive: true,
  maintainAspectRatio: false,
  plugins: {
    legend: {
      labels: { color: '#94a3b8', font: { family: "'Inter'", size: 10, weight: 600 } }
    }
  },
  scales: {
    x: {
      grid: { color: 'rgba(255,255,255,0.05)' },
      ticks: { color: '#64748b', font: { family: "'JetBrains Mono'", size: 9 } }
    },
    y: {
      grid: { color: 'rgba(255,255,255,0.05)' },
      ticks: { color: '#64748b', font: { family: "'JetBrains Mono'", size: 9 } }
    }
  }
};

function initCharts() {
  const tCtx = $('time-chart').getContext('2d');
  const sCtx = $('speedup-chart').getContext('2d');

  timeChart = new Chart(tCtx, {
    type: 'bar',
    data: {
      labels: ['Serial', 'Pthread', 'OpenMP'],
      datasets: [{
        label: 'Wall Time (s)',
        data: [0, 0, 0],
        backgroundColor: ['rgba(245, 158, 11, 0.4)', 'rgba(139, 92, 246, 0.4)', 'rgba(16, 185, 129, 0.4)'],
        borderColor: ['#f59e0b', '#8b5cf6', '#10b981'],
        borderWidth: 2, borderRadius: 6
      }]
    },
    options: { ...chartDefaults, plugins: { ...chartDefaults.plugins, legend: { display: false } } }
  });

  speedupChart = new Chart(sCtx, {
    type: 'line',
    data: {
      labels: ['1T', '2T', '4T', '6T', '8T', '12T', '16T'],
      datasets: [
        { label: 'Pthread', data: [], borderColor: '#8b5cf6', tension: 0.4, pointRadius: 3 },
        { label: 'OpenMP', data: [], borderColor: '#10b981', tension: 0.4, pointRadius: 3 }
      ]
    },
    options: chartDefaults
  });
}

function updateCharts(results, res, maxIter) {
  timeChart.data.datasets[0].data = [results.serial || 0, results.pthread || 0, results.openmp || 0];
  timeChart.update();

  const pts = [1, 2, 4, 6, 8, 12, 16];
  
  if (results.serial) {
    speedupChart.data.datasets[0].data = pts.map(t => (results.serial / simulateTiming('pthread', res, maxIter, t)).toFixed(2));
    speedupChart.data.datasets[1].data = pts.map(t => (results.serial / simulateTiming('openmp', res, maxIter, t)).toFixed(2));
    
    speedupChart.update();
  }
}

// --- UI Interaction ---

let results = {}, running = false;
const $ = id => document.getElementById(id);

function setStatus(id, status) {
  const el = $(id);
  el.className = 'status-tag status-' + status;
  el.textContent = status.toUpperCase();
}

function logConsole(msg) {
  const c = $('console');
  const div = document.createElement('div');
  div.textContent = `> [${new Date().toLocaleTimeString()}] ${msg}`;
  c.appendChild(div);
  c.scrollTop = c.scrollHeight;
}

async function runBenchmark() {
  if (running) return;
  running = true;
  results = {};
  $('run-btn').disabled = true;

  const res = parseInt($('resolution').value);
  const maxIter = parseInt($('max-iter').value) || 1000;
  const threads = parseInt($('thread-count').value);
  const method = $('method').value;
  const methods = method === 'all' ? ['serial', 'pthread', 'openmp'] : [method];

  logConsole(`Starting benchmark: ${res}x${res}, ${threads} threads`);

  ['serial', 'pthread', 'openmp'].forEach(m => {
    setStatus('status-' + m, 'idle');
    $(`row-${m}`).classList.remove('active');
  });

  for (const m of methods) {
    setStatus('status-' + m, 'running');
    $(`row-${m}`).classList.add('active');
    $('active-model').textContent = m.toUpperCase();
    logConsole(`Executing ${m.toUpperCase()} model...`);
    
    const simTime = simulateTiming(m, res, maxIter, threads);
    const delay = Math.min(simTime * 400 + 300, 1500);

    const startTime = performance.now();
    const ticker = setInterval(() => {
      $('elapsed-time').textContent = ((performance.now() - startTime) / 1000).toFixed(3) + 's';
    }, 50);

    await new Promise(r => setTimeout(r, delay));
    clearInterval(ticker);

    results[m] = simTime;
    setStatus('status-' + m, 'done');
    $(`row-${m}`).classList.remove('active');
    renderMandelbrot($('main-canvas'), 400, 225, Math.min(maxIter, 200));
    
    logConsole(`Completed ${m.toUpperCase()} in ${simTime.toFixed(4)}s`);

    // Update Stats
    $('pps').textContent = ((res * res) / simTime / 1e6).toFixed(2);
    if (results.serial) {
        const sp = (results.serial / simTime).toFixed(2);
        $('peak-speedup').textContent = sp + '×';
        $('peak-eff').textContent = ((sp / threads) * 100).toFixed(1) + '%';
    }
  }

  logConsole("Benchmark cycle finished. Analysis complete.");
  updateCharts(results, res, maxIter);
  renderTable();
  $('run-btn').disabled = false;
  running = false;
}

function renderTable() {
  const tbody = $('results-table');
  const threads = parseInt($('thread-count').value);
  const res = parseInt($('resolution').value);
  const rows = Object.entries(results).map(([m, t]) => {
    const sp = results.serial ? (results.serial / t).toFixed(2) : '1.00';
    const eff = (sp / (m === 'serial' ? 1 : threads) * 100).toFixed(1);
    return `
      <tr>
        <td style="font-weight:700; color:#fff; text-transform:uppercase; font-size:0.75rem;">${m}</td>
        <td class="font-mono">${t.toFixed(4)}s</td>
        <td class="font-mono" style="color:var(--accent-emerald);">${sp}x</td>
        <td class="font-mono">${eff}%</td>
        <td class="font-mono">${m === 'serial' ? 1 : threads}</td>
        <td class="font-mono">${((res * res) / t / 1e6).toFixed(2)}M</td>
      </tr>
    `;
  });
  tbody.innerHTML = rows.join('');
}

function exportCSV() {
  const lines = ['Method,Time(s),Speedup,Efficiency(%),Threads'];
  const threads = $('thread-count').value;
  Object.entries(results).forEach(([m, t]) => {
    const sp = results.serial ? (results.serial / t).toFixed(4) : '1.0000';
    const eff = (sp / (m === 'serial' ? 1 : threads) * 100).toFixed(2);
    lines.push(`${m},${t.toFixed(6)},${sp},${eff},${m === 'serial' ? 1 : threads}`);
  });
  const blob = new Blob([lines.join('\n')], { type: 'text/csv' });
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url; a.download = `mandelbrot_${Date.now()}.csv`; a.click();
  logConsole("Data exported to CSV.");
}

// --- Initialization ---

window.addEventListener('DOMContentLoaded', () => {
  initCharts();
  const mainCanvas = $('main-canvas');
  if (mainCanvas) {
    renderMandelbrot(mainCanvas, 400, 225, 100);
  }

  $('run-btn').addEventListener('click', runBenchmark);
  $('export-btn').addEventListener('click', exportCSV);
  
  // Thread Control Sync
  const tSlider = $('thread-count');
  const tInput = $('thread-input');
  
  tSlider.addEventListener('input', e => {
      tInput.value = e.target.value;
  });
  
  tInput.addEventListener('input', e => {
      let val = parseInt(e.target.value);
      if (val < 1) val = 1;
      if (val > 64) val = 64;
      tSlider.value = val;
  });

  // Method Selection Logic
  $('method').addEventListener('change', e => {
      if (e.target.value === 'serial') {
          tSlider.value = 1;
          tInput.value = 1;
          tSlider.disabled = true;
          tInput.disabled = true;
          logConsole("Method set to Serial. Threads locked to 1.");
      } else {
          tSlider.disabled = false;
          tInput.disabled = false;
          tSlider.value = 4;
          tInput.value = 4;
          logConsole(`Method set to ${e.target.value.toUpperCase()}. Threads reset to 4.`);
      }
  });
  
  $('main-canvas').addEventListener('click', handleCanvasClick);
  $('reset-zoom-btn').addEventListener('click', resetViewport);
  
  $('reset-btn').addEventListener('click', () => {
    logConsole("Resetting dashboard...");
    setTimeout(() => location.reload(), 500);
  });
});

function switchTab(name, btn) {
  document.querySelectorAll('.tab').forEach(t => t.classList.remove('active'));
  document.querySelectorAll('.code-pane').forEach(p => p.style.display = 'none');
  btn.classList.add('active');
  $(name).style.display = 'block';
}

function copyCode(id) {
  const code = $(id).innerText;
  navigator.clipboard.writeText(code).then(() => {
    logConsole("Source code copied to clipboard.");
  });
}
