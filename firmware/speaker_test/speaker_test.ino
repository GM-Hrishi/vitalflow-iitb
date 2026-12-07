/*
 * speaker_test: speaker-only test for the VitalFlow unit (ESP32-S3 + MAX98357A + speaker).
 * No TFT, sensors or buttons are used.
 *
 * Wiring (pins only):
 *   MAX98357A BCLK -> GPIO20, LRC -> GPIO21, DIN -> GPIO47
 *   MAX98357A VIN -> 5V, GND -> GND, SD -> VIN, GAIN -> GND
 *   Speaker + and - -> the amp's output terminals only (never to GND)
 *
 * Arduino IDE: ESP32S3 Dev Module, PSRAM OPI, Flash 16MB,
 *   USB CDC On Boot = Disabled, Upload Mode = UART0, port = the UART USB port (COM3).
 *   Serial Monitor: 115200.
 *
 * Plays, then repeats after a 2 s pause:
 *   1) 1 kHz beeps at 4 rising volume levels  (SPK LEVEL lines)
 *   2) a pitch sweep at 500, 1000, 2000 Hz     (SPK PITCH lines)
 * PASS means you heard it. The Serial lines only prove the I2S driver started.
 * Same I2S setup as all_hw_test.ino and the main firmware (legacy driver/i2s.h).
 */
#include <Arduino.h>
#include <driver/i2s.h>

#define I2S_BCLK 20
#define I2S_LRC  21
#define I2S_DOUT 47

#define SAMPLE_RATE 16000
#define BEEP_MS     400
#define GAP_MS      400

bool ampOk = false;

bool ampInit() {
  i2s_config_t cfg = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
    .sample_rate = SAMPLE_RATE,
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

// One sine beep, hz at level (0..32767), 20 ms fade in and out so it does not click.
void beep(int hz, int level) {
  const int total = (SAMPLE_RATE * BEEP_MS) / 1000;
  const int ramp = SAMPLE_RATE / 50;
  int16_t buf[256 * 2];
  float phase = 0, inc = 2.0f * PI * hz / SAMPLE_RATE;
  int done = 0;
  size_t w;
  while (done < total) {
    int chunk = total - done;
    if (chunk > 256) chunk = 256;
    for (int i = 0; i < chunk; i++) {
      int pos = done + i, left = total - pos;
      int edge = pos < left ? pos : left;
      float env = edge >= ramp ? 1.0f : (float)edge / ramp;
      int16_t s = (int16_t)(sinf(phase) * level * env);
      buf[2 * i] = s;
      buf[2 * i + 1] = s;
      phase += inc;
      if (phase > 2.0f * PI) phase -= 2.0f * PI;
    }
    i2s_write(I2S_NUM_0, buf, chunk * 2 * sizeof(int16_t), &w, portMAX_DELAY);
    done += chunk;
  }
  memset(buf, 0, sizeof(buf));
  i2s_write(I2S_NUM_0, buf, sizeof(buf), &w, portMAX_DELAY);
  delay(GAP_MS);
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("\n[SPK] speaker_test starting");
  Serial.printf("[SPK] pins BCLK=%d LRC=%d DIN=%d, %d Hz, 16-bit stereo\n",
                I2S_BCLK, I2S_LRC, I2S_DOUT, SAMPLE_RATE);
  ampOk = ampInit();
  if (ampOk) Serial.println("[SPK] PASS I2S driver started. Now listen: you should hear beeps.");
  else Serial.println("[SPK] FAIL I2S driver did not start. Nothing will play.");
}

void loop() {
  if (!ampOk) {
    delay(2000);
    return;
  }
  static const int levels[] = {2000, 6000, 12000, 20000};
  for (int i = 0; i < 4; i++) {
    Serial.printf("[SPK] LEVEL %d of 4 (1000 Hz, amplitude %d)\n", i + 1, levels[i]);
    beep(1000, levels[i]);
  }
  static const int pitches[] = {500, 1000, 2000};
  for (int i = 0; i < 3; i++) {
    Serial.printf("[SPK] PITCH %d Hz\n", pitches[i]);
    beep(pitches[i], 8000);
  }
  Serial.println("[SPK] round done, repeating in 2 s");
  delay(2000);
}
