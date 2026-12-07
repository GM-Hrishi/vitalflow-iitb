/*
 * voice_alerts_test: plays the spoken alerts (voice_clips.h) through the MAX98357A amp.
 * Speaker-only test for the VitalFlow unit: no TFT, sensors or buttons are used.
 *
 * Wiring (pins only):
 *   MAX98357A BCLK -> GPIO20, LRC -> GPIO21, DIN -> GPIO47
 *   MAX98357A VIN -> 5V, GND -> GND, SD -> VIN, GAIN -> GND
 *   Speaker + and - -> the amp's output terminals only (never to GND)
 *
 * Arduino IDE: ESP32S3 Dev Module, PSRAM OPI, Flash 16MB,
 *   USB CDC On Boot = Disabled, Upload Mode = UART0, port = the UART USB port (COM3).
 *   Partition scheme: 16M Flash (3MB APP/9.9MB FATFS). Serial Monitor: 115200, "Newline".
 *
 * What it does:
 *   - 3 s after boot it says every phrase once, in order.
 *   - Then type in the Serial Monitor and press Enter:
 *       1 .. 11   say that phrase          a   say them all
 *       v80       set volume to 80 %       l   list the phrases
 *       (volume 1..150 %; the amp clips above 100 %, so raise it in steps)
 *
 * Keep voice_clips.h in this folder. To change a voice, replace the file in voice_src/
 * and run make_voice_clips.py again (see the top of that file).
 * Same I2S setup as all_hw_test.ino and vitalflow_v4.ino (legacy driver/i2s.h).
 */
#include <Arduino.h>
#include <driver/i2s.h>
#include "voice_clips.h"

#define I2S_BCLK 20
#define I2S_LRC  21
#define I2S_DOUT 47

#define PAUSE_BETWEEN_MS 900

bool ampOk = false;
int volPct = 80;  // starting volume

bool ampInit() {
  i2s_config_t cfg = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
    .sample_rate = VOICE_RATE,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
    .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
    .communication_format = I2S_COMM_FORMAT_STAND_I2S,
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 8,
    .dma_buf_len = 256,
    .use_apll = false,
    .tx_desc_auto_clear = true,
    .fixed_mclk = 0
  };
  i2s_pin_config_t pins = {
    .mck_io_num = I2S_PIN_NO_CHANGE,
    .bck_io_num = I2S_BCLK,
    .ws_io_num = I2S_LRC,
    .data_out_num = I2S_DOUT,
    .data_in_num = I2S_PIN_NO_CHANGE
  };
  if (i2s_driver_install(I2S_NUM_0, &cfg, 0, NULL) != ESP_OK) return false;
  if (i2s_set_pin(I2S_NUM_0, &pins) != ESP_OK) return false;
  return true;
}

// Plays one clip: mono samples sent to both channels, scaled by volPct.
void say(uint8_t id) {
  if (!ampOk || id >= VOICE_CLIP_COUNT) return;
  const VoiceClip &c = VOICE_CLIPS[id];
  Serial.printf("[VOX] %u: \"%s\" (%.2f s, volume %d %%)\n", id + 1, c.text, (float)c.n / VOICE_RATE, volPct);
  int16_t buf[256 * 2];
  uint32_t done = 0;
  size_t w;
  while (done < c.n) {
    uint32_t chunk = c.n - done;
    if (chunk > 256) chunk = 256;
    for (uint32_t i = 0; i < chunk; i++) {
      int32_t s = ((int32_t)c.data[done + i] * volPct) / 100;
      if (s > 32767) s = 32767;
      if (s < -32768) s = -32768;
      buf[2 * i] = (int16_t)s;
      buf[2 * i + 1] = (int16_t)s;
    }
    i2s_write(I2S_NUM_0, buf, chunk * 2 * sizeof(int16_t), &w, portMAX_DELAY);
    done += chunk;
  }
  memset(buf, 0, sizeof(buf));  // flush with silence so the last bit is not cut off
  i2s_write(I2S_NUM_0, buf, sizeof(buf), &w, portMAX_DELAY);
}

void sayAll() {
  for (uint8_t i = 0; i < VOICE_CLIP_COUNT; i++) {
    say(i);
    delay(PAUSE_BETWEEN_MS);
  }
}

void listClips() {
  for (uint8_t i = 0; i < VOICE_CLIP_COUNT; i++) {
    Serial.printf("[VOX]   %u  %s\n", i + 1, VOICE_CLIPS[i].text);
  }
  Serial.println("[VOX] type a number, 'a' (all), 'vNN' (volume %), 'l' (list)");
}

void handleLine(String s) {
  s.trim();
  if (s.length() == 0) return;
  if (s[0] == 'a') {
    sayAll();
  } else if (s[0] == 'l') {
    listClips();
  } else if (s[0] == 'v') {
    int v = s.substring(1).toInt();
    if (v >= 1 && v <= 150) {
      volPct = v;
      Serial.printf("[VOX] volume set to %d %%\n", volPct);
    } else {
      Serial.println("[VOX] volume must be 1 to 150");
    }
  } else {
    int n = s.toInt();
    if (n >= 1 && n <= VOICE_CLIP_COUNT) say(n - 1);
    else Serial.println("[VOX] not a phrase number; type 'l' to list");
  }
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("\n[VOX] voice_alerts_test starting");
  Serial.printf("[VOX] pins BCLK=%d LRC=%d DIN=%d, %d Hz, %u phrases\n", I2S_BCLK, I2S_LRC, I2S_DOUT, VOICE_RATE,
                VOICE_CLIP_COUNT);
  ampOk = ampInit();
  if (!ampOk) {
    Serial.println("[VOX] FAIL I2S driver did not start. Nothing will play.");
    return;
  }
  Serial.println("[VOX] PASS I2S driver started. Saying every phrase in 3 s, listen now.");
  listClips();
  delay(3000);
  sayAll();
  Serial.println("[VOX] done. Type a number, 'a', 'vNN' or 'l'.");
}

void loop() {
  static String line;
  while (Serial.available()) {
    char ch = (char)Serial.read();
    if (ch == '\n' || ch == '\r') {
      handleLine(line);
      line = "";
    } else if (line.length() < 16) {
      line += ch;
    }
  }
  delay(5);
}
