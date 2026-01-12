(function (global) {
  'use strict';

  // Communication facade. Every function is a stub with a TODO so the transport
  // layer (serial/SPI/I2C/etc.) can be added without touching UI logic.
  var useMock = !!global.PID_MOCK_TRANSPORT;

  var mock = {
    input: 1.0,
    masterInput: 1.0,
    sw1: false,
    sw2: true,
    pid: { kp: 0.8, ki: 0.2, kd: 0.05, dtMs: 100 },
    actuator: 0,
    plantInput: 0,
    output: 0,
    actMin: -100,
    actMax: 100,
    lastTimeMs: Date.now()
  };

  function clamp(value, min, max) {
    return Math.max(min, Math.min(max, value));
  }

  function updateMockDynamics() {
    var now = Date.now();
    var dt = (now - mock.lastTimeMs) / 1000;
    if (dt <= 0) {
      return;
    }
    var target = mock.sw1 ? mock.masterInput : mock.input;
    var noise = (Math.random() - 0.5) * 0.2;
    mock.actuator = clamp(target * 0.6 + noise, mock.actMin, mock.actMax);
    mock.plantInput = mock.actuator;
    mock.output += (dt / 1.2) * (mock.plantInput - mock.output);
    mock.output += noise * 0.2;
    mock.lastTimeMs = now;
  }

  function notImplemented(name) {
    return Promise.reject(new Error(name + ' transport not implemented'));
  }

  async function getInput() {
    // TODO: implement transport (serial/SPI/...) to read operator setpoint.
    if (!useMock) return notImplemented('getInput');
    return mock.input;
  }

  async function setInput(value) {
    // TODO: implement transport (serial/SPI/...) to write operator setpoint.
    if (!useMock) return notImplemented('setInput');
    mock.input = Number(value) || 0;
    return true;
  }

  async function getMasterInput() {
    // TODO: implement transport (serial/SPI/...) to read master setpoint.
    if (!useMock) return notImplemented('getMasterInput');
    return mock.masterInput;
  }

  async function setMasterInput(value) {
    // TODO: implement transport (serial/SPI/...) to write master setpoint.
    if (!useMock) return notImplemented('setMasterInput');
    mock.masterInput = Number(value) || 0;
    return true;
  }

  async function getOutput() {
    // TODO: implement transport (serial/SPI/...) to read plant output.
    if (!useMock) return notImplemented('getOutput');
    updateMockDynamics();
    return mock.output;
  }

  async function getActuatorValue() {
    // TODO: implement transport (serial/SPI/...) to read actuator output u(t).
    if (!useMock) return notImplemented('getActuatorValue');
    updateMockDynamics();
    return mock.actuator;
  }

  async function getPlantInput() {
    // TODO: implement transport (serial/SPI/...) to read plant input u1(t).
    if (!useMock) return notImplemented('getPlantInput');
    updateMockDynamics();
    return mock.plantInput;
  }

  async function getPidParams() {
    // TODO: implement transport (serial/SPI/...) to read PID parameters.
    if (!useMock) return notImplemented('getPidParams');
    return {
      kp: mock.pid.kp,
      ki: mock.pid.ki,
      kd: mock.pid.kd,
      dtMs: mock.pid.dtMs
    };
  }

  async function setPidParams(kp, ki, kd, dtMs) {
    // TODO: implement transport (serial/SPI/...) to write PID parameters.
    if (!useMock) return notImplemented('setPidParams');
    mock.pid.kp = Number(kp) || 0;
    mock.pid.ki = Number(ki) || 0;
    mock.pid.kd = Number(kd) || 0;
    mock.pid.dtMs = Number(dtMs) || 0;
    return true;
  }

  async function getSwitches() {
    // TODO: implement transport (serial/SPI/...) to read switch states.
    if (!useMock) return notImplemented('getSwitches');
    return { sw1: !!mock.sw1, sw2: !!mock.sw2 };
  }

  async function setSwitches(sw1, sw2) {
    // TODO: implement transport (serial/SPI/...) to write switch states.
    if (!useMock) return notImplemented('setSwitches');
    mock.sw1 = !!sw1;
    mock.sw2 = !!sw2;
    return true;
  }

  async function getActuatorLimits() {
    // TODO: implement transport (serial/SPI/...) to read actuator limits.
    if (!useMock) return notImplemented('getActuatorLimits');
    return { min: mock.actMin, max: mock.actMax };
  }

  async function setActuatorLimits(minValue, maxValue) {
    // TODO: implement transport (serial/SPI/...) to write actuator limits.
    if (!useMock) return notImplemented('setActuatorLimits');
    var minNum = Number(minValue);
    var maxNum = Number(maxValue);
    if (!isNaN(minNum)) mock.actMin = minNum;
    if (!isNaN(maxNum)) mock.actMax = maxNum;
    if (mock.actMin > mock.actMax) {
      var tmp = mock.actMin;
      mock.actMin = mock.actMax;
      mock.actMax = tmp;
    }
    return true;
  }

  async function getSample() {
    // TODO: implement transport (serial/SPI/...) to read a single multi-signal sample.
    if (!useMock) return notImplemented('getSample');
    updateMockDynamics();
    return {
      time: (Date.now() / 1000),
      r: mock.input,
      mr: mock.masterInput,
      u: mock.actuator,
      u1: mock.plantInput,
      y: mock.output,
      sw1: mock.sw1,
      sw2: mock.sw2
    };
  }

  global.Comm = {
    getInput: getInput,
    setInput: setInput,
    getMasterInput: getMasterInput,
    setMasterInput: setMasterInput,
    getOutput: getOutput,
    getActuatorValue: getActuatorValue,
    getPlantInput: getPlantInput,
    getPidParams: getPidParams,
    setPidParams: setPidParams,
    getSwitches: getSwitches,
    setSwitches: setSwitches,
    getActuatorLimits: getActuatorLimits,
    setActuatorLimits: setActuatorLimits,
    getSample: getSample
  };
})(window);
