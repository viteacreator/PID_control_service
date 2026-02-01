#pragma once

static const char UI_PAGE[] = R"HTML(
<!doctype html>
<html>
<head>
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <title>Pico W PID Control Client</title>
  <style>
    body {
      font-family: Verdana, Arial, sans-serif;
      background: #f5f2e9;
      margin: 20px;
    }

    .card {
      background: #fff;
      border: 2px solid #222;
      padding: 12px;
      margin-bottom: 12px;
    }

    .card-title {
      font-weight: bold;
      margin-bottom: 8px;
    }

    .card-grid {
      display: grid;
      grid-template-columns: minmax(280px, 420px) 1fr;
      gap: 16px;
      align-items: start;
    }

    .section-title {
      font-weight: bold;
      margin-top: 10px;
    }

    .controls {
      display: flex;
      flex-wrap: wrap;
      gap: 8px;
      align-items: center;
      margin-top: 6px;
    }

    .controls label {
      display: inline-flex;
      align-items: center;
      gap: 6px;
    }

    button {
      padding: 8px 12px;
      margin: 4px;
      border: 2px solid #222;
      background: #eae2d0;
    }

    button:active {
      background: #f5f2e9;
    }

    button.is-active {
      background: #f5f2e9;
    }

    input:not([type='checkbox']):not([type='color']),
    select {
      padding: 6px;
      border: 2px solid #222;
      margin: 4px;
      width: 110px;
    }

    input[type='checkbox'] {
      width: auto;
      padding: 0;
      border: 0;
      margin: 0;
      vertical-align: middle;
    }

    input[type='color'] {
      appearance: none;
      -webkit-appearance: none;
      padding: 0;
      border: 2px solid #222;
      margin: 0;
      width: 28px;
      height: 20px;
      background: transparent;
    }

    input.field-small {
      width: 70px;
    }

    canvas {
      border: 2px solid #222;
      background: #fff;
      width: 100%;
      height: 360px;
    }

    .summary-box {
      border: 2px solid #222;
      padding: 8px;
      margin-top: 8px;
      font-size: 12px;
      white-space: pre-line;
    }

    .status-line {
      font-size: 12px;
      margin-top: 6px;
    }

    .table {
      width: 100%;
      border-collapse: collapse;
      margin-top: 8px;
      font-size: 12px;
    }

    .table th,
    .table td {
      border: 2px solid #222;
      padding: 6px;
      text-align: left;
    }

    @media (max-width: 980px) {
      .card-grid {
        grid-template-columns: 1fr;
      }

      canvas {
        height: 300px;
      }
    }
  </style>
</head>
<body>
  <h2>Pico W PID Control Client</h2>

  <div class="card" id="card_acquisition">
    <div class="card-title">Data acquisition and manual configuration</div>
    <div class="card-grid">
      <div>
        <div class="section-title">Acquisition</div>
        <div class="controls">
          <label>Samples
            <input id="acq_samples" type="number" class="field-small" min="10" step="10" value="100">
          </label>
          <label>Period (ms)
            <input id="acq_period_ms" type="number" class="field-small" min="10" step="10" value="200">
          </label>
        </div>
        <div class="controls">
          <button id="btn_acq_start">Start acquisition</button>
          <button id="btn_acq_stop">Stop</button>
          <button id="btn_acq_reset">Reset data</button>
        </div>
        <div class="status-line">Status: <span id="acq_status">IDLE</span> | Samples: <span id="acq_count">0</span> | Error: <span id="acq_error">none</span></div>

        <div class="section-title">Configuration read/write</div>
        <div class="controls">
          <label>Operator r(t)
            <input id="cfg_ref" type="number" value="0">
          </label>
          <label>Master m_r(t)
            <input id="cfg_master" type="number" value="0">
          </label>
        </div>
        <div class="controls">
          <label><input id="cfg_sw1" type="checkbox"> SW1 use master</label>
          <label><input id="cfg_sw2" type="checkbox"> SW2 feedback enable</label>
        </div>
        <div class="controls">
          <label>Kp <input id="cfg_kp" type="number" value="0.8"></label>
          <label>Ki <input id="cfg_ki" type="number" value="0.2"></label>
          <label>Kd <input id="cfg_kd" type="number" value="0.05"></label>
          <label>dT (ms) <input id="cfg_dt" type="number" class="field-small" value="100"></label>
        </div>
        <div class="controls">
          <label>Act min <input id="cfg_act_min" type="number" class="field-small" value="-100"></label>
          <label>Act max <input id="cfg_act_max" type="number" class="field-small" value="100"></label>
        </div>
        <div class="controls">
          <button id="btn_read_cfg">Read config</button>
          <button id="btn_write_cfg">Write config</button>
          <button id="btn_cache_pid">Cache PID baseline</button>
        </div>
        <div class="status-line">Config status: <span id="cfg_status">OK</span></div>
        <div class="status-line">Baseline PID: <span id="pid_baseline">none</span></div>

        <div class="section-title">Plot visibility</div>
        <div class="controls">
          <label><input type="checkbox" id="show_r" checked> r(t)</label>
          <input type="color" id="color_r" value="#000000">
          <label><input type="checkbox" id="show_mr" checked> m_r(t)</label>
          <input type="color" id="color_mr" value="#555555">
          <label><input type="checkbox" id="show_u" checked> u(t)</label>
          <input type="color" id="color_u" value="#9b9b9b">
          <label><input type="checkbox" id="show_u1" checked> u1(t)</label>
          <input type="color" id="color_u1" value="#6abf4b">
          <label><input type="checkbox" id="show_y" checked> y(t)</label>
          <input type="color" id="color_y" value="#b00000">
        </div>
      </div>
      <div>
        <canvas id="acq_plot" width="900" height="360"></canvas>
        <div class="status-line">Signals: input, actuator, plant input, and output over time.</div>
      </div>
    </div>
  </div>

  <div class="card" id="card_identification">
    <div class="card-title">System identification</div>
    <div class="card-grid">
      <div>
        <div class="section-title">Identification setup</div>
        <div class="controls">
          <label>Input signal
            <select id="id_input_signal">
              <option value="r">r(t) operator</option>
              <option value="mr">m_r(t) master</option>
              <option value="u">u(t) actuator</option>
              <option value="u1">u1(t) plant input</option>
            </select>
          </label>
        </div>
        <div class="controls">
          <button id="btn_identify">Run identification</button>
        </div>
        <div class="controls">
          <label>Model for tuning
            <select id="id_model_select">
              <option value="first">First order</option>
              <option value="second">Second order</option>
              <option value="advanced">Advanced</option>
            </select>
          </label>
        </div>
        <div class="section-title">Plot visibility</div>
        <div class="controls">
          <label><input type="checkbox" id="show_id_measured" checked> measured y(t)</label>
          <input type="color" id="color_id_measured" value="#222222">
          <label><input type="checkbox" id="show_id_first" checked> first order</label>
          <input type="color" id="color_id_first" value="#3a6ea5">
          <label><input type="checkbox" id="show_id_second" checked> second order</label>
          <input type="color" id="color_id_second" value="#6abf4b">
          <label><input type="checkbox" id="show_id_advanced" checked> advanced</label>
          <input type="color" id="color_id_advanced" value="#b00000">
        </div>
        <div class="summary-box" id="id_summary">Run identification to see model summaries.</div>
        <div class="status-line">Status: <span id="id_status">IDLE</span></div>
      </div>
      <div>
        <canvas id="id_plot" width="900" height="360"></canvas>
        <div class="status-line">Measured output vs identified models.</div>
      </div>
    </div>
  </div>

  <div class="card" id="card_tuning">
    <div class="card-title">PID tuning</div>
    <div class="card-grid">
      <div>
        <div class="section-title">Tuning setup</div>
        <div class="controls">
          <label>Use model
            <select id="tuning_model_select">
              <option value="first">First order</option>
              <option value="second">Second order</option>
              <option value="advanced">Advanced</option>
            </select>
          </label>
        </div>
        <div class="controls">
          <label><input type="checkbox" id="method_simc" checked> SIMC (lambda)</label>
          <label><input type="checkbox" id="method_imc" checked> Stability margin</label>
          <label><input type="checkbox" id="method_opt" checked> Heuristic search</label>
        </div>
        <div class="controls">
          <button id="btn_tune">Compute PID</button>
        </div>
        <div class="controls">
          <label>Selected method
            <select id="tuning_method_select"></select>
          </label>
          <button id="btn_apply_pid">Apply selected PID</button>
          <button id="btn_restore_pid">Restore previous PID</button>
        </div>
        <div class="status-line">Baseline PID: <span id="tuning_baseline">none</span></div>
        <div class="section-title">Plot visibility</div>
        <div class="controls">
          <label><input type="checkbox" id="show_tune_ref" checked> reference</label>
          <input type="color" id="color_tune_ref" value="#777777">
          <label><input type="checkbox" id="show_tune_old" checked> baseline</label>
          <input type="color" id="color_tune_old" value="#b00000">
          <label><input type="checkbox" id="show_tune_sel" checked> selected PID</label>
          <input type="color" id="color_tune_sel" value="#6abf4b">
        </div>
        <table class="table">
          <thead>
            <tr>
              <th>Method</th>
              <th>Kp</th>
              <th>Ki</th>
              <th>Kd</th>
            </tr>
          </thead>
          <tbody id="tuning_table_body"></tbody>
        </table>
      </div>
      <div>
        <canvas id="tuning_plot" width="900" height="360"></canvas>
        <div class="status-line">Closed-loop simulation: baseline vs tuned PID.</div>
      </div>
    </div>
  </div>

  <script>
    // Offline workflow: acquire data -> stop system -> identify model -> tune PID -> apply or restore.
    (function () {
      'use strict';

      var acqData = { t: [], r: [], mr: [], u: [], u1: [], y: [] };
      var identData = null;
      var tuneData = null;

      function q(id) { return document.getElementById(id); }
      function api(url, cb) {
        var x = new XMLHttpRequest();
        x.onreadystatechange = function () {
          if (x.readyState === 4 && x.status === 200) {
            try { cb(JSON.parse(x.responseText)); } catch (e) {}
          }
        };
        x.open('GET', url, true);
        x.setRequestHeader('Cache-Control', 'no-cache');
        x.send();
      }

      function updateColorSwatches() {
        var ids = [
          'color_r', 'color_mr', 'color_u', 'color_u1', 'color_y',
          'color_id_measured', 'color_id_first', 'color_id_second', 'color_id_advanced',
          'color_tune_ref', 'color_tune_old', 'color_tune_sel'
        ];
        ids.forEach(function (id) {
          var el = q(id);
          if (el) el.style.background = el.value;
        });
      }

      function setBaselineLabel(labelId, pid) {
        var el = q(labelId);
        if (!el) return;
        if (!pid) {
          el.textContent = 'none';
          return;
        }
        el.textContent = 'Kp=' + pid.kp.toFixed(3) +
          ' Ki=' + pid.ki.toFixed(3) +
          ' Kd=' + pid.kd.toFixed(3) +
          ' dT=' + pid.dt + 'ms';
      }

      function updateConfigUI(data) {
        if (!data) return;
        q('cfg_status').textContent = data.ok ? 'OK' : 'ERROR';
        q('cfg_ref').value = data.r.toFixed(3);
        q('cfg_master').value = data.mr.toFixed(3);
        q('cfg_sw1').checked = !!data.sw1;
        q('cfg_sw2').checked = !!data.sw2;
        q('cfg_kp').value = data.kp.toFixed(3);
        q('cfg_ki').value = data.ki.toFixed(3);
        q('cfg_kd').value = data.kd.toFixed(3);
        q('cfg_dt').value = data.dt;
        q('cfg_act_min').value = data.act_min.toFixed(2);
        q('cfg_act_max').value = data.act_max.toFixed(2);
        if (data.pid_old_valid) {
          setBaselineLabel('pid_baseline', data.pid_old);
          setBaselineLabel('tuning_baseline', data.pid_old);
        }
      }

      function readConfig() {
        api('/api/config/get', updateConfigUI);
      }

      function writeConfig() {
        var url = '/api/config/set?r=' + encodeURIComponent(q('cfg_ref').value) +
          '&mr=' + encodeURIComponent(q('cfg_master').value) +
          '&sw1=' + (q('cfg_sw1').checked ? 1 : 0) +
          '&sw2=' + (q('cfg_sw2').checked ? 1 : 0) +
          '&kp=' + encodeURIComponent(q('cfg_kp').value) +
          '&ki=' + encodeURIComponent(q('cfg_ki').value) +
          '&kd=' + encodeURIComponent(q('cfg_kd').value) +
          '&dt=' + encodeURIComponent(q('cfg_dt').value) +
          '&act_min=' + encodeURIComponent(q('cfg_act_min').value) +
          '&act_max=' + encodeURIComponent(q('cfg_act_max').value);
        api(url, updateConfigUI);
      }

      function cachePid() {
        api('/api/pid/cache', updateConfigUI);
      }

      function applySelectedPid() {
        var method = q('tuning_method_select').value;
        if (!method) return;
        api('/api/pid/apply?method=' + encodeURIComponent(method), updateConfigUI);
      }

      function restorePid() {
        api('/api/pid/restore', updateConfigUI);
      }

      function startAcq() {
        var count = parseInt(q('acq_samples').value, 10) || 100;
        var period = parseInt(q('acq_period_ms').value, 10) || 200;
        api('/api/acq/start?count=' + count + '&period=' + period, updateState);
      }

      function stopAcq() {
        api('/api/acq/stop', updateState);
      }

      function resetAcq() {
        api('/api/acq/reset', updateState);
        acqData = { t: [], r: [], mr: [], u: [], u1: [], y: [] };
        drawAcq();
      }

      function refreshAcqData() {
        api('/api/acq/data', function (data) {
          if (!data) return;
          acqData = data;
          drawAcq();
        });
      }

      function startIdentification() {
        var input = q('id_input_signal').value;
        api('/api/ident/start?input=' + encodeURIComponent(input), function () {
          refreshIdentification();
        });
      }

      function refreshIdentification() {
        api('/api/ident/result', function (data) {
          if (!data) return;
          identData = data;
          q('id_status').textContent = data.status.toUpperCase();
          updateIdentSummary();
          drawIdent();
          if (data.status === 'running') {
            setTimeout(refreshIdentification, 400);
          }
        });
      }

      function startTuning() {
        var model = q('tuning_model_select').value;
        var methods = [];
        if (q('method_simc').checked) methods.push('simc');
        if (q('method_imc').checked) methods.push('sm');
        if (q('method_opt').checked) methods.push('opt');
        var url = '/api/tune/start?model=' + encodeURIComponent(model) +
          '&methods=' + encodeURIComponent(methods.join(','));
        api(url, function () {
          refreshTuning();
        });
      }

      function refreshTuning() {
        api('/api/tune/result', function (data) {
          if (!data) return;
          tuneData = data;
          updateTuningTable();
          updateMethodSelect();
          drawTuning();
          if (data.status === 'running') {
            setTimeout(refreshTuning, 400);
          }
        });
      }

      function updateMethodSelect() {
        var select = q('tuning_method_select');
        select.innerHTML = '';
        if (!tuneData || !tuneData.methods) return;
        Object.keys(tuneData.methods).forEach(function (key) {
          var opt = document.createElement('option');
          opt.value = key;
          opt.textContent = methodLabel(key);
          select.appendChild(opt);
        });
        if (select.options.length) {
          select.value = select.options[0].value;
        }
      }

      function updateTuningTable() {
        var body = q('tuning_table_body');
        body.innerHTML = '';
        if (!tuneData || !tuneData.methods) return;
        Object.keys(tuneData.methods).forEach(function (key) {
          var pid = tuneData.methods[key];
          var row = document.createElement('tr');
          row.innerHTML = '<td>' + methodLabel(key) + '</td>' +
            '<td>' + pid.kp.toFixed(3) + '</td>' +
            '<td>' + pid.ki.toFixed(3) + '</td>' +
            '<td>' + pid.kd.toFixed(3) + '</td>';
          body.appendChild(row);
        });
      }

      function updateIdentSummary() {
        if (!identData || !identData.first && !identData.second && !identData.advanced) {
          q('id_summary').textContent = 'Run identification to see model summaries.';
          return;
        }
        var lines = [];
        if (identData.first) {
          lines.push('First order: gain=' + identData.first.gain.toFixed(3) +
            ' tau=' + identData.first.tau.toFixed(3) +
            ' mse=' + identData.first.mse.toFixed(5));
        }
        if (identData.second) {
          lines.push('Second order: gain=' + identData.second.gain.toFixed(3) +
            ' mse=' + identData.second.mse.toFixed(5));
        }
        if (identData.advanced) {
          lines.push('Advanced: gain=' + identData.advanced.gain.toFixed(3) +
            ' tau=' + identData.advanced.tau.toFixed(3) +
            ' delay=' + identData.advanced.delay.toFixed(3) + 's' +
            ' mse=' + identData.advanced.mse.toFixed(5));
        }
        q('id_summary').textContent = lines.join('\n');
      }

      function methodLabel(key) {
        if (key === 'simc') return 'SIMC (lambda)';
        if (key === 'sm') return 'Stability margin';
        if (key === 'opt') return 'Heuristic search';
        return key;
      }

      function resizeCanvas(canvas) {
        var dpr = window.devicePixelRatio || 1;
        var rect = canvas.getBoundingClientRect();
        var cssW = Math.max(1, Math.floor(rect.width));
        var cssH = Math.max(1, Math.floor(rect.height));
        var pxW = Math.floor(cssW * dpr);
        var pxH = Math.floor(cssH * dpr);
        if (canvas.width !== pxW || canvas.height !== pxH) {
          canvas.width = pxW;
          canvas.height = pxH;
        }
        var ctx = canvas.getContext('2d');
        ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
        return { width: cssW, height: cssH, ctx: ctx };
      }

      function drawPlot(canvas, series, yLabel) {
        if (!canvas) return;
        var size = resizeCanvas(canvas);
        var ctx = size.ctx;
        var padL = 36, padR = 8, padT = 8, padB = 22;
        var w = size.width - padL - padR;
        var h = size.height - padT - padB;
        var inset = 0.10 * h;
        ctx.clearRect(0, 0, size.width, size.height);
        ctx.strokeStyle = '#222';
        ctx.strokeRect(padL, padT, w, h);

        var values = [];
        series.forEach(function (s) { values = values.concat(s.data); });
        if (!values.length) values = [0, 1];
        var max = Math.max.apply(null, values);
        var min = Math.min.apply(null, values);
        var range = (max - min) || 1;

        ctx.fillStyle = '#222';
        ctx.font = '10px Arial';
        ctx.fillText(yLabel, 4, padT + 10);
        for (var t = 0; t <= 4; t++) {
          var ty = padT + inset + (1 - (t / 4)) * (h - 2 * inset);
          var val = (min + (t / 4) * range).toFixed(2);
          ctx.fillText(val, 2, ty + 3);
          ctx.strokeStyle = '#ededed';
          ctx.beginPath();
          ctx.moveTo(padL, ty);
          ctx.lineTo(padL + w, ty);
          ctx.stroke();
        }

        function plotLine(data, color) {
          ctx.strokeStyle = color;
          ctx.beginPath();
          for (var i = 0; i < data.length; i++) {
            var x = padL + i * (w / Math.max(1, data.length - 1));
            var ypix = padT + inset + (1 - ((data[i] - min) / range)) * (h - 2 * inset);
            if (i === 0) ctx.moveTo(x, ypix); else ctx.lineTo(x, ypix);
          }
          ctx.stroke();
        }

        series.forEach(function (s) {
          plotLine(s.data, s.color);
        });
      }

      function drawAcq() {
        var series = [];
        if (q('show_r').checked) series.push({ data: acqData.r || [], color: q('color_r').value });
        if (q('show_mr').checked) series.push({ data: acqData.mr || [], color: q('color_mr').value });
        if (q('show_u').checked) series.push({ data: acqData.u || [], color: q('color_u').value });
        if (q('show_u1').checked) series.push({ data: acqData.u1 || [], color: q('color_u1').value });
        if (q('show_y').checked) series.push({ data: acqData.y || [], color: q('color_y').value });
        drawPlot(q('acq_plot'), series, 'value');
      }

      function drawIdent() {
        var series = [];
        if (q('show_id_measured').checked) {
          series.push({ data: acqData.y || [], color: q('color_id_measured').value });
        }
        if (q('show_id_first').checked && identData && identData.first) {
          series.push({ data: identData.first.yhat || [], color: q('color_id_first').value });
        }
        if (q('show_id_second').checked && identData && identData.second) {
          series.push({ data: identData.second.yhat || [], color: q('color_id_second').value });
        }
        if (q('show_id_advanced').checked && identData && identData.advanced) {
          series.push({ data: identData.advanced.yhat || [], color: q('color_id_advanced').value });
        }
        drawPlot(q('id_plot'), series, 'y(t)');
      }

      function drawTuning() {
        if (!tuneData || !tuneData.response) return;
        var method = q('tuning_method_select').value;
        var series = [];
        if (q('show_tune_ref').checked) {
          series.push({ data: tuneData.response.ref || [], color: q('color_tune_ref').value });
        }
        if (q('show_tune_old').checked) {
          series.push({ data: tuneData.response.old || [], color: q('color_tune_old').value });
        }
        if (q('show_tune_sel').checked && method && tuneData.response[method]) {
          series.push({ data: tuneData.response[method], color: q('color_tune_sel').value });
        }
        drawPlot(q('tuning_plot'), series, 'y(t)');
      }

      function updateState(data) {
        if (!data) return;
        q('acq_count').textContent = data.acq_count;
        var phase = data.phase || 'idle';
        q('acq_status').textContent = phase.toUpperCase();
        q('acq_error').textContent = data.error || 'none';
        if (data.acq_running || phase === 'acq_done') {
          refreshAcqData();
        }
      }

      function pollState() {
        api('/api/state', updateState);
      }

      q('btn_acq_start').addEventListener('click', startAcq);
      q('btn_acq_stop').addEventListener('click', stopAcq);
      q('btn_acq_reset').addEventListener('click', resetAcq);
      q('btn_read_cfg').addEventListener('click', readConfig);
      q('btn_write_cfg').addEventListener('click', writeConfig);
      q('btn_cache_pid').addEventListener('click', cachePid);
      q('btn_identify').addEventListener('click', startIdentification);
      q('btn_tune').addEventListener('click', startTuning);
      q('btn_apply_pid').addEventListener('click', applySelectedPid);
      q('btn_restore_pid').addEventListener('click', restorePid);
      q('id_model_select').addEventListener('change', function () {
        q('tuning_model_select').value = q('id_model_select').value;
      });

      q('show_r').addEventListener('change', drawAcq);
      q('show_mr').addEventListener('change', drawAcq);
      q('show_u').addEventListener('change', drawAcq);
      q('show_u1').addEventListener('change', drawAcq);
      q('show_y').addEventListener('change', drawAcq);
      q('color_r').addEventListener('change', function () { updateColorSwatches(); drawAcq(); });
      q('color_mr').addEventListener('change', function () { updateColorSwatches(); drawAcq(); });
      q('color_u').addEventListener('change', function () { updateColorSwatches(); drawAcq(); });
      q('color_u1').addEventListener('change', function () { updateColorSwatches(); drawAcq(); });
      q('color_y').addEventListener('change', function () { updateColorSwatches(); drawAcq(); });

      q('show_id_measured').addEventListener('change', drawIdent);
      q('show_id_first').addEventListener('change', drawIdent);
      q('show_id_second').addEventListener('change', drawIdent);
      q('show_id_advanced').addEventListener('change', drawIdent);
      q('color_id_measured').addEventListener('change', function () { updateColorSwatches(); drawIdent(); });
      q('color_id_first').addEventListener('change', function () { updateColorSwatches(); drawIdent(); });
      q('color_id_second').addEventListener('change', function () { updateColorSwatches(); drawIdent(); });
      q('color_id_advanced').addEventListener('change', function () { updateColorSwatches(); drawIdent(); });

      q('tuning_method_select').addEventListener('change', drawTuning);
      q('show_tune_ref').addEventListener('change', drawTuning);
      q('show_tune_old').addEventListener('change', drawTuning);
      q('show_tune_sel').addEventListener('change', drawTuning);
      q('color_tune_ref').addEventListener('change', function () { updateColorSwatches(); drawTuning(); });
      q('color_tune_old').addEventListener('change', function () { updateColorSwatches(); drawTuning(); });
      q('color_tune_sel').addEventListener('change', function () { updateColorSwatches(); drawTuning(); });

      updateColorSwatches();
      readConfig();
      pollState();
      setInterval(pollState, 500);
    })();
  </script>
</body>
</html>

)HTML";

