(function (global) {
  'use strict';

  function createState() {
    var state = {
      sampleMs: 200,
      maxSamples: 100,
      acquisitionRunning: false,
      samples: { t: [], r: [], mr: [], u: [], u1: [], y: [] },
      config: {
        pid: { kp: 0.8, ki: 0.2, kd: 0.05, dtMs: 100 },
        pidOld: null,
        sw1: false,
        sw2: true,
        actMin: -100,
        actMax: 100
      },
      identification: {
        models: {},
        selectedKey: 'first'
      },
      tuning: {
        model: null,
        methods: {}
      },
      events: {}
    };

    // Simple event bus so acquisition -> identification -> tuning data flow stays explicit.
    state.on = function (name, cb) {
      if (!state.events[name]) state.events[name] = [];
      state.events[name].push(cb);
    };

    state.emit = function (name, payload) {
      var listeners = state.events[name] || [];
      for (var i = 0; i < listeners.length; i++) {
        listeners[i](payload);
      }
    };

    return state;
  }

  function init() {
    var state = createState();
    global.PID_STATE = state;

    // Acquisition fills state.samples and caches baseline PID values.
    global.initAcquisition(state);
    // Identification consumes state.samples and writes state.identification.models.
    global.initIdentification(state);
    // Tuning consumes identified models plus baseline PID for comparison.
    global.initTuning(state);
  }

  if (document.readyState === 'loading') {
    document.addEventListener('DOMContentLoaded', init);
  } else {
    init();
  }
})(window);
