/**
 * Hardware transport layer for Kinetic Web Configurator.
 * Supports Web Serial (USB-C @ 115200 baud) and Web Bluetooth (Nordic UART Service).
 */
(function () {
  "use strict";

  const NUS_SERVICE_UUID = "6e400001-b5a3-f393-e0a9-e50e24dcca9e";
  const NUS_RX_CHAR_UUID = "6e400002-b5a3-f393-e0a9-e50e24dcca9e";
  const NUS_TX_CHAR_UUID = "6e400003-b5a3-f393-e0a9-e50e24dcca9e";

  const enc = new TextEncoder();
  const dec = new TextDecoder();

  class KineticTransport {
    constructor() {
      this.mode = "wasm"; // "wasm" | "serial" | "ble"
      this.serialPort = null;
      this.serialWriter = null;
      this.serialReader = null;
      this.bleDevice = null;
      this.bleRxChar = null;
      this.rxLineBuf = "";
      this.pendingResolve = null;
      this.pendingTimer = null;
      this._cmdChain = Promise.resolve();
      this.onDisconnect = null;
    }

    isConnected() {
      return (
        (this.mode === "serial" && this.serialPort !== null) ||
        (this.mode === "ble" && this.bleDevice !== null && this.bleDevice.gatt?.connected)
      );
    }

    _handleIncomingChunk(text) {
      this.rxLineBuf += text;
      const nl = this.rxLineBuf.indexOf("\n");
      if (nl !== -1) {
        const line = this.rxLineBuf.slice(0, nl).trim();
        this.rxLineBuf = this.rxLineBuf.slice(nl + 1);
        if (this.pendingResolve) {
          const resolve = this.pendingResolve;
          this.pendingResolve = null;
          clearTimeout(this.pendingTimer);
          this.pendingTimer = null;
          resolve(line);
        }
      }
    }

    async connectSerial() {
      if (!("serial" in navigator)) {
        throw new Error("Web Serial is not supported in this browser (use Chrome or Edge).");
      }
      await this.disconnect();
      const port = await navigator.serial.requestPort();
      await port.open({ baudRate: 115200 });
      this.serialPort = port;
      this.serialWriter = port.writable.getWriter();
      this.mode = "serial";
      this._pumpSerial(port);
    }

    async _pumpSerial(port) {
      const reader = port.readable.getReader();
      this.serialReader = reader;
      try {
        while (true) {
          const { value, done } = await reader.read();
          if (done) break;
          if (value) {
            this._handleIncomingChunk(dec.decode(value, { stream: true }));
          }
        }
      } catch (_err) {
        // Port closed or unplugged
      } finally {
        reader.releaseLock();
        this.serialReader = null;
        if (this.mode === "serial") {
          await this.disconnect();
        }
      }
    }

    async connectBle() {
      if (!("bluetooth" in navigator)) {
        throw new Error("Web Bluetooth is not supported in this browser (use Chrome or Edge).");
      }
      await this.disconnect();
      const device = await navigator.bluetooth.requestDevice({
        filters: [{ services: [NUS_SERVICE_UUID] }],
        optionalServices: [NUS_SERVICE_UUID],
      });
      device.addEventListener("gattserverdisconnected", () => {
        if (this.mode === "ble") {
          this.mode = "wasm";
          this.bleDevice = null;
          this.bleRxChar = null;
          if (typeof this.onDisconnect === "function") this.onDisconnect();
        }
      });
      const server = await device.gatt.connect();
      const service = await server.getPrimaryService(NUS_SERVICE_UUID);
      const txChar = await service.getCharacteristic(NUS_TX_CHAR_UUID);
      const rxChar = await service.getCharacteristic(NUS_RX_CHAR_UUID);

      await txChar.startNotifications();
      txChar.addEventListener("characteristicvaluechanged", (evt) => {
        const dv = evt.target.value;
        this._handleIncomingChunk(dec.decode(dv));
      });

      this.bleDevice = device;
      this.bleRxChar = rxChar;
      this.mode = "ble";
    }

    sendCommand(cmd, timeoutMs = 1200) {
      const run = () => this._sendCommandRaw(cmd, timeoutMs);
      const next = this._cmdChain.then(run, run);
      this._cmdChain = next.catch(() => {});
      return next;
    }

    async _sendCommandRaw(cmd, timeoutMs = 1200) {
      const payload = enc.encode(cmd.trim() + "\n");
      this.rxLineBuf = "";
      const promise = new Promise((resolve, reject) => {
        this.pendingResolve = resolve;
        this.pendingTimer = setTimeout(() => {
          this.pendingResolve = null;
          reject(new Error(`Timeout waiting for response to "${cmd}"`));
        }, timeoutMs);
      });

      if (this.mode === "serial" && this.serialWriter) {
        await this.serialWriter.write(payload);
      } else if (this.mode === "ble" && this.bleRxChar) {
        const chunk = 20;
        for (let i = 0; i < payload.length; i += chunk) {
          await this.bleRxChar.writeValueWithoutResponse(payload.subarray(i, i + chunk));
        }
      } else {
        clearTimeout(this.pendingTimer);
        this.pendingResolve = null;
        throw new Error("Hardware transport is not connected.");
      }

      return promise;
    }

    async disconnect() {
      const wasHardware = this.mode !== "wasm";
      if (this.serialReader) {
        try { await this.serialReader.cancel(); } catch (_e) {}
        this.serialReader = null;
      }
      if (this.serialWriter) {
        try { this.serialWriter.releaseLock(); } catch (_e) {}
        this.serialWriter = null;
      }
      if (this.serialPort) {
        try { await this.serialPort.close(); } catch (_e) {}
        this.serialPort = null;
      }
      if (this.bleDevice && this.bleDevice.gatt?.connected) {
        try { this.bleDevice.gatt.disconnect(); } catch (_e) {}
      }
      this.bleDevice = null;
      this.bleRxChar = null;
      this.mode = "wasm";
      if (wasHardware && typeof this.onDisconnect === "function") {
        this.onDisconnect();
      }
    }
  }

  window.KineticTransport = KineticTransport;
})();
