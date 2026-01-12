(function (global) {
  'use strict';

  // Card 3: tune PID values from the selected model and compare with baseline PID.
  function initTuning(state) {
    var ui = {
      modelSelect: document.getElementById('tuning_model_select'),
      methodZn: document.getElementById('method_zn'),
      methodImc: document.getElementById('method_imc'),
      methodOpt: document.getElementById('method_opt'),
      runButton: document.getElementById('btn_tune'),
      plotMethod: document.getElementById('tuning_plot_method'),
      baseline: document.getElementById('tuning_baseline'),
      tableBody: document.getElementById('tuning_table_body'),
      plot: document.getElementById('tuning_plot')
    };

    function setBaselineLabel() {
      var p = state.config.pidOld || state.config.pid;
      if (!p) {
        ui.baseline.textContent = 'none';
        return;
      }
      ui.baseline.textContent = 'Kp=' + p.kp.toFixed(3) +
        ' Ki=' + p.ki.toFixed(3) +
        ' Kd=' + p.kd.toFixed(3) +
        ' dT=' + p.dtMs + 'ms';
    }

    function resizeCanvas(canvas) {
      var displayWidth = canvas.clientWidth;
      var displayHeight = canvas.clientHeight;
      if (canvas.width !== displayWidth || canvas.height !== displayHeight) {
        canvas.width = displayWidth;
        canvas.height = displayHeight;
      }
    }

    function simulateStepResponse(model, ts, steps) {
      var u = new Array(steps);
      for (var i = 0; i < steps; i++) u[i] = 1;
      return simulatePlant(model, u, ts);
    }

    function simulatePlant(model, u, ts) {
      var n = u.length;
      var y = new Array(n);
      if (model.type === 'first') {
        var yPrev = 0;
        var uPrev = 0;
        for (var k = 0; k < n; k++) {
          yPrev = model.a * yPrev + model.b * uPrev;
          y[k] = yPrev;
          uPrev = u[k];
        }
        return y;
      }
      if (model.type === 'second') {
        var y1 = 0, y2 = 0, u1 = 0, u2 = 0;
        for (var j = 0; j < n; j++) {
          var next = model.a1 * y1 + model.a2 * y2 + model.b1 * u1 + model.b2 * u2;
          y[j] = next;
          y2 = y1;
          y1 = next;
          u2 = u1;
          u1 = u[j];
        }
        return y;
      }
      if (model.type === 'fopdt') {
        var delay = Math.max(0, model.delaySamples || 0);
        var buffer = [];
        for (var m = 0; m <= delay; m++) buffer.push(0);
        var out = 0;
        for (var t = 0; t < n; t++) {
          var uDelay = buffer.shift();
          buffer.push(u[t]);
          var alpha = ts / Math.max(model.tau, ts);
          out = out + alpha * (model.gain * uDelay - out);
          y[t] = out;
        }
        return y;
      }
      return y;
    }

    function estimateFopdtFromResponse(y, ts) {
      var n = y.length;
      if (n < 5) return { gain: 1, tau: ts, delay: 0 };
      var y0 = y[0];
      var yFinal = 0;
      var span = Math.max(1, Math.floor(n * 0.1));
      for (var i = 0; i < span; i++) yFinal += y[n - 1 - i];
      yFinal /= span;
      var gain = yFinal - y0;
      if (Math.abs(gain) < 1e-6) gain = 1;
      var delayIndex = -1;
      var tauIndex = -1;
      var yDelay = y0 + 0.02 * gain;
      var yTau = y0 + 0.632 * gain;
      for (var k = 0; k < n; k++) {
        if (delayIndex < 0 && ((gain >= 0 && y[k] >= yDelay) || (gain < 0 && y[k] <= yDelay))) {
          delayIndex = k;
        }
        if (tauIndex < 0 && ((gain >= 0 && y[k] >= yTau) || (gain < 0 && y[k] <= yTau))) {
          tauIndex = k;
          break;
        }
      }
      if (delayIndex < 0) delayIndex = 0;
      if (tauIndex < 0) tauIndex = n - 1;
      var delay = delayIndex * ts;
      var tau = Math.max(ts, (tauIndex - delayIndex) * ts);
      return { gain: gain, tau: tau, delay: delay };
    }

    function deriveFopdt(model, ts) {
      if (model.type === 'first') {
        return { gain: model.gain, tau: model.tau, delay: 0 };
      }
      if (model.type === 'fopdt') {
        return { gain: model.gain, tau: model.tau, delay: (model.delaySamples || 0) * ts };
      }
      var response = simulateStepResponse(model, ts, 120);
      return estimateFopdtFromResponse(response, ts);
    }

    function tuneZieglerNichols(fopdt, ts) {
      var gain = fopdt.gain || 1;
      var tau = Math.max(fopdt.tau, ts);
      var delay = Math.max(fopdt.delay, ts);
      var kp = 1.2 * tau / (gain * delay);
      var ti = 2 * delay;
      var td = 0.5 * delay;
      return { kp: kp, ki: kp / ti, kd: kp * td };
    }

    function tuneStabilityMargin(fopdt, ts) {
      var gain = fopdt.gain || 1;
      var tau = Math.max(fopdt.tau, ts);
      var delay = Math.max(fopdt.delay, ts);
      var lambda = Math.max(3 * delay, tau);
      var kp = tau / (gain * (lambda + delay));
      var ti = tau + delay / 2;
      var td = (tau * delay) / (2 * tau + delay);
      return { kp: kp, ki: kp / ti, kd: kp * td };
    }

    function simulateClosedLoop(model, pid, ts, steps) {
      var y = new Array(steps);
      var u = new Array(steps);
      var integral = 0;
      var prevError = 0;
      var y1 = 0, y2 = 0, u1 = 0, u2 = 0;
      var delay = Math.max(0, model.delaySamples || 0);
      var buffer = [];
      for (var i = 0; i <= delay; i++) buffer.push(0);

      for (var k = 0; k < steps; k++) {
        var setpoint = 1;
        var error = setpoint - y1;
        integral += error * ts;
        var derivative = (error - prevError) / ts;
        var control = pid.kp * error + pid.ki * integral + pid.kd * derivative;
        u[k] = control;

        var next = 0;
        if (model.type === 'first') {
          next = model.a * y1 + model.b * u1;
        } else if (model.type === 'second') {
          next = model.a1 * y1 + model.a2 * y2 + model.b1 * u1 + model.b2 * u2;
        } else if (model.type === 'fopdt') {
          var uDelay = buffer.shift();
          buffer.push(control);
          var alpha = ts / Math.max(model.tau, ts);
          next = y1 + alpha * (model.gain * uDelay - y1);
        }

        y[k] = next;
        y2 = y1;
        y1 = next;
        u2 = u1;
        u1 = control;
        prevError = error;
      }
      return y;
    }

    function costForPid(model, pid, ts) {
      var response = simulateClosedLoop(model, pid, ts, 160);
      var cost = 0;
      for (var i = 0; i < response.length; i++) {
        var error = 1 - response[i];
        cost += error * error;
        if (response[i] > 1.1) cost += (response[i] - 1.1) * 10;
      }
      return cost;
    }

    function tuneHeuristic(model, ts, basePid) {
      var best = { kp: basePid.kp, ki: basePid.ki, kd: basePid.kd };
      var bestCost = costForPid(model, best, ts);
      for (var i = 0; i < 40; i++) {
        var kp = basePid.kp * (0.5 + Math.random());
        var ki = basePid.ki * (0.5 + Math.random());
        var kd = basePid.kd * (0.5 + Math.random());
        var candidate = { kp: kp, ki: ki, kd: kd };
        var cost = costForPid(model, candidate, ts);
        if (cost < bestCost) {
          bestCost = cost;
          best = candidate;
        }
      }
      return best;
    }

    function updateTable(methods) {
      ui.tableBody.innerHTML = '';
      var keys = Object.keys(methods);
      for (var i = 0; i < keys.length; i++) {
        var name = keys[i];
        var pid = methods[name];
        var row = document.createElement('tr');
        row.innerHTML = '<td>' + name + '</td>' +
          '<td>' + pid.kp.toFixed(3) + '</td>' +
          '<td>' + pid.ki.toFixed(3) + '</td>' +
          '<td>' + pid.kd.toFixed(3) + '</td>';
        ui.tableBody.appendChild(row);
      }
    }

    function updatePlotMethodList(methods) {
      ui.plotMethod.innerHTML = '';
      var keys = Object.keys(methods);
      for (var i = 0; i < keys.length; i++) {
        var opt = document.createElement('option');
        opt.value = keys[i];
        opt.textContent = keys[i];
        ui.plotMethod.appendChild(opt);
      }
    }

    function drawPlot() {
      if (!ui.plot) return;
      var methodKey = ui.plotMethod.value;
      var tuned = state.tuning.methods[methodKey];
      if (!tuned) return;
      var model = state.tuning.model;
      if (!model) return;
      resizeCanvas(ui.plot);

      var baseline = state.config.pidOld || state.config.pid;
      var ts = state.sampleMs / 1000;
      var oldResponse = baseline ? simulateClosedLoop(model, baseline, ts, 160) : [];
      var newResponse = simulateClosedLoop(model, tuned, ts, 160);
      var refLine = new Array(newResponse.length);
      for (var i = 0; i < refLine.length; i++) refLine[i] = 1;

      var series = [
        { data: refLine, color: '#777' },
        { data: oldResponse, color: '#b00000' },
        { data: newResponse, color: '#6abf4b' }
      ];

      var values = [];
      for (var s = 0; s < series.length; s++) {
        values = values.concat(series[s].data);
      }
      if (values.length === 0) values = [0, 1];
      var max = Math.max.apply(null, values);
      var min = Math.min.apply(null, values);
      var range = (max - min) || 1;

      var ctx = ui.plot.getContext('2d');
      var padL = 36, padR = 8, padT = 8, padB = 22;
      var w = ui.plot.width - padL - padR;
      var h = ui.plot.height - padT - padB;
      var inset = 0.10 * h;
      ctx.clearRect(0, 0, ui.plot.width, ui.plot.height);
      ctx.strokeStyle = '#222';
      ctx.strokeRect(padL, padT, w, h);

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

      for (var i2 = 0; i2 < series.length; i2++) {
        plotLine(series[i2].data, series[i2].color);
      }
    }

    function computeTuning() {
      var modelKey = ui.modelSelect.value || state.identification.selectedKey;
      var model = state.identification.models[modelKey];
      if (!model) {
        return;
      }
      state.tuning.model = model;
      var ts = state.sampleMs / 1000;
      var fopdt = deriveFopdt(model, ts);
      var methods = {};
      if (ui.methodZn.checked) {
        methods['Ziegler-Nichols'] = tuneZieglerNichols(fopdt, ts);
      }
      if (ui.methodImc.checked) {
        methods['Stability margin'] = tuneStabilityMargin(fopdt, ts);
      }
      if (ui.methodOpt.checked) {
        var basePid = methods['Stability margin'] || methods['Ziegler-Nichols'] || { kp: 1, ki: 0, kd: 0 };
        methods['Heuristic search'] = tuneHeuristic(model, ts, basePid);
      }
      state.tuning.methods = methods;
      updateTable(methods);
      updatePlotMethodList(methods);
      drawPlot();
    }

    ui.runButton.addEventListener('click', computeTuning);
    ui.plotMethod.addEventListener('change', drawPlot);

    state.on('models', function (ident) {
      var models = ident.models || {};
      var keys = Object.keys(models);
      if (!keys.length) return;
      ui.modelSelect.innerHTML = '';
      for (var i = 0; i < keys.length; i++) {
        var opt = document.createElement('option');
        opt.value = keys[i];
        opt.textContent = keys[i];
        ui.modelSelect.appendChild(opt);
      }
      ui.modelSelect.value = ident.selectedKey || keys[0];
      setBaselineLabel();
    });

    setBaselineLabel();
  }

  global.initTuning = initTuning;
})(window);
