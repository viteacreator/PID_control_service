(function (global) {
  'use strict';

  // Card 2: identify models from acquisition data and compare with measured output.
  function initIdentification(state) {
    var ui = {
      inputSelect: document.getElementById('id_input_signal'),
      runButton: document.getElementById('btn_identify'),
      modelSelect: document.getElementById('id_model_select'),
      showMeasured: document.getElementById('show_id_measured'),
      showFirst: document.getElementById('show_id_first'),
      showSecond: document.getElementById('show_id_second'),
      showAdvanced: document.getElementById('show_id_advanced'),
      summary: document.getElementById('id_summary'),
      status: document.getElementById('id_status'),
      plot: document.getElementById('id_plot')
    };

    function setStatus(text) {
      if (ui.status) ui.status.textContent = text;
    }

    function resizeCanvas(canvas) {
      var displayWidth = canvas.clientWidth;
      var displayHeight = canvas.clientHeight;
      if (canvas.width !== displayWidth || canvas.height !== displayHeight) {
        canvas.width = displayWidth;
        canvas.height = displayHeight;
      }
    }

    function computeMSE(y, yhat) {
      var n = Math.min(y.length, yhat.length);
      if (n === 0) return 0;
      var sum = 0;
      for (var i = 0; i < n; i++) {
        var e = y[i] - yhat[i];
        sum += e * e;
      }
      return sum / n;
    }

    function simulateFirstOrder(u, a, b, y0) {
      var n = u.length;
      var yhat = new Array(n);
      yhat[0] = y0 || 0;
      for (var k = 1; k < n; k++) {
        yhat[k] = a * yhat[k - 1] + b * u[k - 1];
      }
      return yhat;
    }

    function fitFirstOrder(u, y, ts) {
      var n = Math.min(u.length, y.length);
      if (n < 3) return null;
      var sYY = 0, sYU = 0, sUU = 0, sYk = 0, sUk = 0;
      for (var k = 1; k < n; k++) {
        var y1 = y[k - 1];
        var u1 = u[k - 1];
        var yk = y[k];
        sYY += y1 * y1;
        sYU += y1 * u1;
        sUU += u1 * u1;
        sYk += y1 * yk;
        sUk += u1 * yk;
      }
      var det = sYY * sUU - sYU * sYU;
      if (Math.abs(det) < 1e-6) return null;
      var a = (sYk * sUU - sUk * sYU) / det;
      var b = (sUk * sYY - sYk * sYU) / det;
      var yhat = simulateFirstOrder(u, a, b, y[0]);
      var mse = computeMSE(y, yhat);
      var tau = (a > 0 && a < 1) ? (-ts / Math.log(a)) : ts;
      var gain = (1 - a) !== 0 ? b / (1 - a) : 0;
      return {
        type: 'first',
        a: a,
        b: b,
        gain: gain,
        tau: tau,
        yhat: yhat,
        mse: mse
      };
    }

    function solveLinearSystem(matrix, vector) {
      var n = vector.length;
      var a = [];
      var b = vector.slice();
      for (var i = 0; i < n; i++) {
        a[i] = matrix[i].slice();
      }
      for (var col = 0; col < n; col++) {
        var pivot = col;
        for (var row = col + 1; row < n; row++) {
          if (Math.abs(a[row][col]) > Math.abs(a[pivot][col])) {
            pivot = row;
          }
        }
        if (Math.abs(a[pivot][col]) < 1e-8) return null;
        if (pivot !== col) {
          var tmpRow = a[col];
          a[col] = a[pivot];
          a[pivot] = tmpRow;
          var tmpVal = b[col];
          b[col] = b[pivot];
          b[pivot] = tmpVal;
        }
        var diag = a[col][col];
        for (var k = col; k < n; k++) a[col][k] /= diag;
        b[col] /= diag;
        for (var r = 0; r < n; r++) {
          if (r === col) continue;
          var factor = a[r][col];
          for (var c = col; c < n; c++) a[r][c] -= factor * a[col][c];
          b[r] -= factor * b[col];
        }
      }
      return b;
    }

    function simulateSecondOrder(u, a1, a2, b1, b2, y0, y1) {
      var n = u.length;
      var yhat = new Array(n);
      yhat[0] = y0 || 0;
      yhat[1] = y1 || yhat[0];
      for (var k = 2; k < n; k++) {
        yhat[k] = a1 * yhat[k - 1] + a2 * yhat[k - 2] + b1 * u[k - 1] + b2 * u[k - 2];
      }
      return yhat;
    }

    function fitSecondOrder(u, y) {
      var n = Math.min(u.length, y.length);
      if (n < 5) return null;
      var m = [
        [0, 0, 0, 0],
        [0, 0, 0, 0],
        [0, 0, 0, 0],
        [0, 0, 0, 0]
      ];
      var v = [0, 0, 0, 0];
      for (var k = 2; k < n; k++) {
        var x0 = y[k - 1];
        var x1 = y[k - 2];
        var x2 = u[k - 1];
        var x3 = u[k - 2];
        var yk = y[k];
        var xs = [x0, x1, x2, x3];
        for (var i = 0; i < 4; i++) {
          for (var j = 0; j < 4; j++) {
            m[i][j] += xs[i] * xs[j];
          }
          v[i] += xs[i] * yk;
        }
      }
      var params = solveLinearSystem(m, v);
      if (!params) return null;
      var a1 = params[0];
      var a2 = params[1];
      var b1 = params[2];
      var b2 = params[3];
      var yhat = simulateSecondOrder(u, a1, a2, b1, b2, y[0], y[1]);
      var mse = computeMSE(y, yhat);
      var denom = 1 - a1 - a2;
      var gain = denom !== 0 ? (b1 + b2) / denom : 0;
      return {
        type: 'second',
        a1: a1,
        a2: a2,
        b1: b1,
        b2: b2,
        gain: gain,
        yhat: yhat,
        mse: mse
      };
    }

    function simulateFopdt(u, gain, tau, delaySamples, y0, ts) {
      var n = u.length;
      var yhat = new Array(n);
      var yPrev = y0 || 0;
      var buffer = [];
      for (var i = 0; i <= delaySamples; i++) buffer.push(0);
      for (var k = 0; k < n; k++) {
        var uDelayed = buffer.shift();
        buffer.push(u[k]);
        var alpha = ts / Math.max(tau, ts);
        yPrev = yPrev + alpha * (gain * uDelayed - yPrev);
        yhat[k] = yPrev;
      }
      return yhat;
    }

    function estimateGain(u, y) {
      var n = Math.min(u.length, y.length);
      var span = Math.max(1, Math.floor(n * 0.1));
      var u0 = 0, u1 = 0, y0 = 0, y1 = 0;
      for (var i = 0; i < span; i++) {
        u0 += u[i];
        y0 += y[i];
        u1 += u[n - 1 - i];
        y1 += y[n - 1 - i];
      }
      u0 /= span; y0 /= span; u1 /= span; y1 /= span;
      var du = u1 - u0;
      if (Math.abs(du) < 1e-6) return 1;
      return (y1 - y0) / du;
    }

    function fitAdvanced(u, y, ts) {
      var n = Math.min(u.length, y.length);
      if (n < 5) return null;
      var guessK = estimateGain(u, y);
      var kMin = guessK * 0.4;
      var kMax = guessK * 1.6;
      if (kMin > kMax) {
        var tmp = kMin; kMin = kMax; kMax = tmp;
      }
      if (Math.abs(kMax - kMin) < 1e-6) {
        kMin = -1; kMax = 1;
      }
      var tauMin = ts;
      var tauMax = Math.max(ts * 2, ts * n * 0.3);
      var maxDelay = Math.min(Math.floor(n * 0.2), 20);

      var best = null;
      var bestMse = Infinity;
      for (var i = 0; i < 60; i++) {
        var gain = kMin + Math.random() * (kMax - kMin);
        var tau = tauMin + Math.random() * (tauMax - tauMin);
        var delay = Math.floor(Math.random() * (maxDelay + 1));
        var yhat = simulateFopdt(u, gain, tau, delay, y[0], ts);
        var mse = computeMSE(y, yhat);
        if (mse < bestMse) {
          bestMse = mse;
          best = {
            type: 'fopdt',
            gain: gain,
            tau: tau,
            delaySamples: delay,
            yhat: yhat,
            mse: mse
          };
        }
      }
      return best;
    }

    function updateSummary(models) {
      if (!ui.summary) return;
      if (!models) {
        ui.summary.textContent = 'Run identification to see model summaries.';
        return;
      }
      var lines = [];
      if (models.first) {
        lines.push('First order: gain=' + models.first.gain.toFixed(3) +
          ' tau=' + models.first.tau.toFixed(3) +
          ' a=' + models.first.a.toFixed(3) +
          ' b=' + models.first.b.toFixed(3) +
          ' mse=' + models.first.mse.toFixed(4));
      }
      if (models.second) {
        lines.push('Second order: gain=' + models.second.gain.toFixed(3) +
          ' a1=' + models.second.a1.toFixed(3) +
          ' a2=' + models.second.a2.toFixed(3) +
          ' b1=' + models.second.b1.toFixed(3) +
          ' b2=' + models.second.b2.toFixed(3) +
          ' mse=' + models.second.mse.toFixed(4));
      }
      if (models.advanced) {
        lines.push('Advanced (FOPDT search): gain=' + models.advanced.gain.toFixed(3) +
          ' tau=' + models.advanced.tau.toFixed(3) +
          ' delay=' + (models.advanced.delaySamples * state.sampleMs / 1000).toFixed(3) + 's' +
          ' mse=' + models.advanced.mse.toFixed(4));
      }
      ui.summary.textContent = lines.join('\n');
    }

    function drawPlot() {
      if (!ui.plot) return;
      resizeCanvas(ui.plot);
      var ctx = ui.plot.getContext('2d');
      var padL = 36, padR = 8, padT = 8, padB = 22;
      var w = ui.plot.width - padL - padR;
      var h = ui.plot.height - padT - padB;
      var inset = 0.10 * h;
      ctx.clearRect(0, 0, ui.plot.width, ui.plot.height);
      ctx.strokeStyle = '#222';
      ctx.strokeRect(padL, padT, w, h);

      var series = [];
      if (ui.showMeasured.checked) series.push({ data: state.samples.y, color: '#222' });
      if (ui.showFirst.checked && state.identification.models.first) {
        series.push({ data: state.identification.models.first.yhat, color: '#3a6ea5' });
      }
      if (ui.showSecond.checked && state.identification.models.second) {
        series.push({ data: state.identification.models.second.yhat, color: '#6abf4b' });
      }
      if (ui.showAdvanced.checked && state.identification.models.advanced) {
        series.push({ data: state.identification.models.advanced.yhat, color: '#b00000' });
      }

      var values = [];
      for (var i = 0; i < series.length; i++) {
        values = values.concat(series[i].data);
      }
      if (values.length === 0) values = [0, 1];
      var max = Math.max.apply(null, values);
      var min = Math.min.apply(null, values);
      var range = (max - min) || 1;

      ctx.fillStyle = '#222';
      ctx.font = '10px Arial';
      ctx.fillText('y(t)', 4, padT + 10);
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
        for (var k = 0; k < data.length; k++) {
          var x = padL + k * (w / Math.max(1, data.length - 1));
          var ypix = padT + inset + (1 - ((data[k] - min) / range)) * (h - 2 * inset);
          if (k === 0) ctx.moveTo(x, ypix); else ctx.lineTo(x, ypix);
        }
        ctx.stroke();
      }

      for (var s = 0; s < series.length; s++) {
        plotLine(series[s].data, series[s].color);
      }
    }

    function runIdentification() {
      var key = ui.inputSelect.value;
      var input = state.samples[key];
      var output = state.samples.y;
      if (!input || !output || input.length < 5 || output.length < 5) {
        setStatus('NOT ENOUGH DATA');
        return;
      }
      setStatus('RUNNING');
      var ts = state.sampleMs / 1000;
      var first = fitFirstOrder(input, output, ts);
      var second = fitSecondOrder(input, output);
      var advanced = fitAdvanced(input, output, ts);
      state.identification.models = {
        first: first,
        second: second,
        advanced: advanced
      };
      updateSummary(state.identification.models);
      drawPlot();
      state.emit('models', state.identification);
      setStatus('DONE');
    }

    ui.runButton.addEventListener('click', runIdentification);
    ui.modelSelect.addEventListener('change', function () {
      state.identification.selectedKey = ui.modelSelect.value;
      state.emit('models', state.identification);
    });

    ui.showMeasured.addEventListener('change', drawPlot);
    ui.showFirst.addEventListener('change', drawPlot);
    ui.showSecond.addEventListener('change', drawPlot);
    ui.showAdvanced.addEventListener('change', drawPlot);

    state.identification.selectedKey = ui.modelSelect.value;
    setStatus('IDLE');
    drawPlot();
  }

  global.initIdentification = initIdentification;
})(window);
