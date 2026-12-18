// MIT License - Copyright (c) fintonlabs.com
#include "blemidi.h"
#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <host/ble_hs.h>

static const char* SERVICE = "03b80e5a-ede8-4b33-a751-6ce34ec4c700";  // the BLE MIDI specification's own
static const char* IO = "7772e5db-3868-4112-a1a9-f2669d106bf3";
static BLEServer* server;
static BLECharacteristic* io;
static volatile bool connected = false, subscribed = false, wanted = false;
static volatile uint16_t mtu = 23, connHandle = 0;

struct Links : BLEServerCallbacks {
  void onConnect(BLEServer* s, ble_gap_conn_desc* desc) override {
    connected = true;
    connHandle = desc->conn_handle;
    mtu = 23;
    s->updateConnParams(desc->conn_handle, 6, 12, 0, 200);  // 7.5 to 15 ms, as the BLE MIDI specification asks
  }
  void onDisconnect(BLEServer*, ble_gap_conn_desc*) override {
    connected = subscribed = false;
    if (wanted) BLEDevice::startAdvertising();
  }
  void onMtuChanged(BLEServer*, ble_gap_conn_desc*, uint16_t m) override { mtu = m; }
};
struct Listener : BLECharacteristicCallbacks {  // nothing goes out until the other side has asked for notifications
  void onSubscribe(BLECharacteristic*, ble_gap_conn_desc*, uint16_t value) override { subscribed = value & 1; }
};

void bleMidiEnable(bool on) {
  wanted = on;
  if (on && !server) {
    BLEDevice::init("FintonLabs Chords");
    BLEDevice::setMTU(64);
    server = BLEDevice::createServer();
    server->setCallbacks(new Links());
    BLEService* service = server->createService(SERVICE);
    io = service->createCharacteristic(IO, BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_WRITE_NR |
                                               BLECharacteristic::PROPERTY_NOTIFY);
    io->setCallbacks(new Listener());
    service->start();
    BLEAdvertising* ad = BLEDevice::getAdvertising();
    ad->addServiceUUID(SERVICE);
    ad->setScanResponse(true);
  }
  if (!server) return;
  if (on) BLEDevice::startAdvertising();
  else {
    BLEDevice::getAdvertising()->stop();
    for (auto& peer : server->getPeerDevices(false)) server->disconnect(peer.first);
  }
}

bool bleMidiConnected() { return connected; }

// A notification the stack has no room for fails, and Arduino's notify() hides that, so packets go straight to NimBLE:
// messages wait here until one is taken, each packet as big as the link allows. A packet is a header byte with the top of a
// 13-bit millisecond time, then each message after a byte with the bottom.
static uint8_t pending[512];
static int pendingLen = 0;
static uint32_t lastSent = 0;

static int sizeOf(uint8_t status) { return status >= 0xF8 ? 1 : (status & 0xF0) == 0xC0 || (status & 0xF0) == 0xD0 ? 2 : 3; }

void bleMidiSend(const uint8_t* bytes, int n) {
  if (!connected || !subscribed) { pendingLen = 0; return; }
  if (pendingLen + n > int(sizeof pending)) return;  // the link is behind by more than a second: let these go
  memcpy(pending + pendingLen, bytes, n);
  pendingLen += n;
}

void bleMidiFlush() {
  if (!connected || !subscribed || !io || !pendingLen || millis() - lastSent < 4) return;
  const int room = constrain(int(mtu) - 3, 20, 128);
  uint8_t packet[128];
  const uint32_t ms = millis();
  int len = 0, used = 0;
  packet[len++] = 0x80 | (ms >> 7 & 0x3F);
  while (used < pendingLen) {
    const int size = sizeOf(pending[used]);
    if (len + 1 + size > room) break;
    packet[len++] = 0x80 | (ms & 0x7F);
    memcpy(packet + len, pending + used, size);
    len += size;
    used += size;
  }
  os_mbuf* om = ble_hs_mbuf_from_flat(packet, len);
  if (!om || ble_gatts_notify_custom(connHandle, io->getHandle(), om) != 0) return;  // try again next time; om is freed
  lastSent = millis();
  memmove(pending, pending + used, pendingLen - used);
  pendingLen -= used;
}
