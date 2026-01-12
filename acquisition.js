(function (global) {
  'use strict';

  // Card 1: acquire samples from the external system, store them, and plot them.
  function initAcquisition(state) {
    var ui = {
      samples: document.getElementById('acq_samples'),
      period: document.getElementById('acq_period_ms'),
      start: document.getElementById('btn_acq_start'),
      stop: document.getElementById('btn_acq_stop'),
      reset: document.getElementById('btn_acq_reset'),
      status: document.getElementById('acq_status'),
      count: document.getElementById('acq_count'),
      plot: document.getElementById('acq_plot'),
      cfgRef: document.getElementById('cfg_ref'),
      cfgMaster: document.getElementById('cfg_master'),
      cfgSw1: document.getElementById('cfg_sw1'),
      cfgSw2: document.getElementById('cfg_sw2'),
      cfgKp: document.getElementById('cfg_kp'),
      cfgKi: document.getElementById('cfg_ki'),
      cfgKd: document.getElementById('cfg_kd'),
      cfgDt: document.getElementById('cfg_dt'),
      cfgActMin: document.getElementById('cfg_act_min'),
      cfgActMax: document.getElementById('cfg_act_max'),
      btnReadCfg: document.getElementById('btn_read_cfg'),
      btnWriteCfg: document.getElementById('btn_write_cfg'),
      btnCachePid: document.getElementById('btn_cache_pid'),
      pidBaseline: document.getElementById('pid_baseline'),
      showR: document.getElementById('show_r'),
      showMr: document.getElementById('show_mr'),
      showU: document.getElementById('show_u'),
      showU1: document.getElementById('show_u1'),
      showY: document.getElementById('show_y'),
      colorR: document.getElementById('color_r'),
      colorMr: document.getElementById('color_mr'),
      colorU: document.getElementById('color_u'),
      colorU1: document.getElementById('color_u1'),
      colorY: document.getElementById('color_y')
    };

    var timer = null;
    var busy = false;
    var sampleIndex = 0;

    function readNumber(input, fallback) {
      if (!input) return fallback;
      var value = Number(input.value);
      if (isNaN(value)) return fallback;
      return value;
    }

    function setStatus(text) {
      if (ui.status) ui.status.textContent = text;
    }

    function setCount() {
      if (ui.count) ui.count.textContent = String(state.samples.y.length);
    }

    function setRunning(running) {
      state.acquisitionRunning = running;
      if (ui.start) ui.start.classList.toggle('is-active', running);
      if (ui.stop) ui.stop.classList.toggle('is-active', !running);
    }

    function updateBaselineLabel() {
      if (!ui.pidBaseline) return;
      if (!state.config.pidOld) {
        ui.pidBaseline.textContent = 'none';
        return;
      }
      var p = state.config.pidOld;
      ui.pidBaseline.textContent = 'Kp=' + p.kp.toFixed(3) +
        ' Ki=' + p.ki.toFixed(3) +
        ' Kd=' + p.kd.toFixed(3) +
        ' dT=' + p.dtMs + 'ms';
    }

    function updateColorSwatches() {
      ui.colorR.style.background = ui.colorR.value;
      ui.colorMr.style.background = ui.colorMr.value;
      ui.colorU.style.background = ui.colorU.value;
      ui.colorU1.style.background = ui.colorU1.value;
      ui.colorY.style.background = ui.colorY.value;
    }

    function resetSamples() {
      state.samples.t = [];
      state.samples.r = [];
      state.samples.mr = [];
      state.samples.u = [];
      state.samples.u1 = [];
      state.samples.y = [];
      sampleIndex = 0;
      setCount();
      drawPlot();
      state.emit('samples', state.samples);
    }

    function trimSamples() {
      while (state.samples.y.length > state.maxSamples) {
        state.samples.t.shift();
        state.samples.r.shift();
        state.samples.mr.shift();
        state.samples.u.shift();
        state.samples.u1.shift();
        state.samples.y.shift();
      }
    }

    function pushSample(sample) {
      var time = sample.time;
      if (typeof time !== 'number') {
        time = (sampleIndex * state.sampleMs) / 1000;
      }
      state.samples.t.push(time);
      state.samples.r.push(sample.r);
      state.samples.mr.push(sample.mr);
      state.samples.u.push(sample.u);
      state.samples.u1.push(sample.u1);
      state.samples.y.push(sample.y);
      sampleIndex += 1;
      trimSamples();
      setCount();
      state.emit('samples', state.samples);
    }

    async function readConfig() {
      try {
        var pid = await global.Comm.getPidParams();
        var switches = await global.Comm.getSwitches();
        var input = await global.Comm.getInput();
        var master = await global.Comm.getMasterInput();
        var limits = await global.Comm.getActuatorLimits();

        ui.cfgRef.value = input.toFixed(3);
        ui.cfgMaster.value = master.toFixed(3);
        ui.cfgSw1.checked = !!switches.sw1;
        ui.cfgSw2.checked = !!switches.sw2;
        ui.cfgKp.value = pid.kp.toFixed(3);
        ui.cfgKi.value = pid.ki.toFixed(3);
        ui.cfgKd.value = pid.kd.toFixed(3);
        ui.cfgDt.value = pid.dtMs;
        ui.cfgActMin.value = limits.min;
        ui.cfgActMax.value = limits.max;

        state.config.pid = {
          kp: pid.kp,
          ki: pid.ki,
          kd: pid.kd,
          dtMs: pid.dtMs
        };
        state.config.sw1 = !!switches.sw1;
        state.config.sw2 = !!switches.sw2;
        state.config.actMin = limits.min;
        state.config.actMax = limits.max;

        if (!state.config.pidOld) {
          state.config.pidOld = {
            kp: pid.kp,
            ki: pid.ki,
            kd: pid.kd,
            dtMs: pid.dtMs
          };
          updateBaselineLabel();
        }
        setStatus('CONFIG READ');
      } catch (err) {
        setStatus('READ FAILED: ' + err.message);
      }
    }

    async function writeConfig() {
      try {
        var kp = readNumber(ui.cfgKp, state.config.pid.kp);
        var ki = readNumber(ui.cfgKi, state.config.pid.ki);
        var kd = readNumber(ui.cfgKd, state.config.pid.kd);
        var dtMs = readNumber(ui.cfgDt, state.config.pid.dtMs);
        var ref = readNumber(ui.cfgRef, 0);
        var master = readNumber(ui.cfgMaster, 0);
        var sw1 = !!ui.cfgSw1.checked;
        var sw2 = !!ui.cfgSw2.checked;
        var actMin = readNumber(ui.cfgActMin, state.config.actMin || -100);
        var actMax = readNumber(ui.cfgActMax, state.config.actMax || 100);

        await global.Comm.setPidParams(kp, ki, kd, dtMs);
        await global.Comm.setInput(ref);
        await global.Comm.setMasterInput(master);
        await global.Comm.setSwitches(sw1, sw2);
        await global.Comm.setActuatorLimits(actMin, actMax);

        state.config.pid = { kp: kp, ki: ki, kd: kd, dtMs: dtMs };
        state.config.sw1 = sw1;
        state.config.sw2 = sw2;
        state.config.actMin = actMin;
        state.config.actMax = actMax;

        setStatus('CONFIG WRITTEN');
      } catch (err) {
        setStatus('WRITE FAILED: ' + err.message);
      }
    }

    function cachePidBaseline() {
      state.config.pidOld = {
        kp: readNumber(ui.cfgKp, 0),
        ki: readNumber(ui.cfgKi, 0),
        kd: readNumber(ui.cfgKd, 0),
        dtMs: readNumber(ui.cfgDt, 0)
      };
      updateBaselineLabel();
      setStatus('BASELINE CACHED');
    }

    async function takeSample() {
      if (busy) return;
      busy = true;
      try {
        var sample = await global.Comm.getSample();
        if (sample) {
          state.config.sw1 = !!sample.sw1;
          state.config.sw2 = !!sample.sw2;
          pushSample(sample);
          drawPlot();
          if (state.samples.y.length >= state.maxSamples) {
            stopAcquisition();
            setStatus('DONE');
          }
        }
      } catch (err) {
        setStatus('ACQ FAILED: ' + err.message);
      } finally {
        busy = false;
      }
    }

    function startAcquisition() {
      if (timer) return;
      state.maxSamples = Math.max(10, readNumber(ui.samples, state.maxSamples));
      state.sampleMs = Math.max(10, readNumber(ui.period, state.sampleMs));
      setRunning(true);
      setStatus('RUNNING');
      timer = setInterval(takeSample, state.sampleMs);
    }

    function stopAcquisition() {
      if (timer) {
        clearInterval(timer);
        timer = null;
      }
      setRunning(false);
      setStatus('STOPPED');
    }

    function resizeCanvas(canvas) {
      var displayWidth = canvas.clientWidth;
      var displayHeight = canvas.clientHeight;
      if (canvas.width !== displayWidth || canvas.height !== displayHeight) {
        canvas.width = displayWidth;
        canvas.height = displayHeight;
      }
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
      if (ui.showR.checked) series.push({ data: state.samples.r, color: ui.colorR.value });
      if (ui.showMr.checked) series.push({ data: state.samples.mr, color: ui.colorMr.value });
      if (ui.showU.checked) series.push({ data: state.samples.u, color: ui.colorU.value });
      if (ui.showU1.checked) series.push({ data: state.samples.u1, color: ui.colorU1.value });
      if (ui.showY.checked) series.push({ data: state.samples.y, color: ui.colorY.value });

      var values = [];
      for (var i = 0; i < series.length; i++) {
        values = values.concat(series[i].data);
      }
      if (values.length === 0) {
        values = [0, 1];
      }
      var max = Math.max.apply(null, values);
      var min = Math.min.apply(null, values);
      var range = (max - min) || 1;

      ctx.fillStyle = '#222';
      ctx.font = '10px Arial';
      ctx.fillText('Value', 2, padT + 10);
      for (var t = 0; t <= 4; t++) {
        var ty = padT + inset + (1 - (t / 4)) * (h - 2 * inset);
        var val = (min + (t / 4) * range).toFixed(1);
        ctx.fillText(val, 2, ty + 3);
        ctx.strokeStyle = '#ededed';
        ctx.beginPath();
        ctx.moveTo(padL, ty);
        ctx.lineTo(padL + w, ty);
        ctx.stroke();
      }

      var t0 = state.samples.t.length ? state.samples.t[0] : 0;
      var tn = state.samples.t.length ? state.samples.t[state.samples.t.length - 1] : 0;
      ctx.fillStyle = '#222';
      ctx.fillText('t0=' + t0.toFixed(1) + 's', padL, padT + h + 14);
      ctx.fillText('t=' + tn.toFixed(1) + 's', padL + w - 60, padT + h + 14);

      function plotLine(data, color) {
        ctx.strokeStyle = color;
        ctx.beginPath();
        for (var k = 0; k < data.length; k++) {
          var x = padL + k * (w / Math.max(1, state.maxSamples - 1));
          var ypix = padT + inset + (1 - ((data[k] - min) / range)) * (h - 2 * inset);
          if (k === 0) ctx.moveTo(x, ypix); else ctx.lineTo(x, ypix);
        }
        ctx.stroke();
      }

      for (var s = 0; s < series.length; s++) {
        plotLine(series[s].data, series[s].color);
      }
    }

    ui.samples.value = state.maxSamples;
    ui.period.value = state.sampleMs;
    updateColorSwatches();
    updateBaselineLabel();
    setRunning(false);
    setCount();
    drawPlot();

    ui.start.addEventListener('click', startAcquisition);
    ui.stop.addEventListener('click', stopAcquisition);
    ui.reset.addEventListener('click', resetSamples);
    ui.btnReadCfg.addEventListener('click', readConfig);
    ui.btnWriteCfg.addEventListener('click', writeConfig);
    ui.btnCachePid.addEventListener('click', cachePidBaseline);

    ui.showR.addEventListener('change', drawPlot);
    ui.showMr.addEventListener('change', drawPlot);
    ui.showU.addEventListener('change', drawPlot);
    ui.showU1.addEventListener('change', drawPlot);
    ui.showY.addEventListener('change', drawPlot);

    ui.colorR.addEventListener('change', function () { updateColorSwatches(); drawPlot(); });
    ui.colorMr.addEventListener('change', function () { updateColorSwatches(); drawPlot(); });
    ui.colorU.addEventListener('change', function () { updateColorSwatches(); drawPlot(); });
    ui.colorU1.addEventListener('change', function () { updateColorSwatches(); drawPlot(); });
    ui.colorY.addEventListener('change', function () { updateColorSwatches(); drawPlot(); });
  }

  global.initAcquisition = initAcquisition;
})(window);
