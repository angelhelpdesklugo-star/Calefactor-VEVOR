// =============================================================================
//  Pruebas de host para vevor_heater.h
// -----------------------------------------------------------------------------
//  Compilan y ejecutan la MISMA cabecera C++ que usa el firmware, sin ESP32.
//  En Windows, desde la raíz del proyecto:
//
//    .\.venv\Scripts\python.exe -m ziglang c++ -std=c++17 -O1 -Wall -Wextra `
//        -I. tests\host_test.cpp -o tests\host_test.exe
//    .\tests\host_test.exe
//
//  (ziglang es opcional; solo se usa para estas pruebas. También sirve
//  g++/clang++ de cualquier sistema: g++ -std=c++17 -I. tests/host_test.cpp)
// =============================================================================

#include "vevor_heater.h"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using vevor::ErrorFamily;
using vevor::Protocol;
using vevor::Status;

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool condition, const std::string &what, int line) {
  ++g_checks;
  if (!condition) {
    ++g_failures;
    std::cerr << "FALLO (linea " << line << "): " << what << "\n";
  }
}

#define CHECK(cond) check((cond), #cond, __LINE__)
#define CHECK_EQ(actual, expected)                                             \
  do {                                                                         \
    ++g_checks;                                                                \
    const auto &_a = (actual);                                                 \
    const auto &_e = (expected);                                               \
    if (!(_a == _e)) {                                                         \
      ++g_failures;                                                            \
      std::cerr << "FALLO (linea " << __LINE__ << "): " #actual " = [" << _a   \
                << "] y se esperaba [" << _e << "]\n";                         \
    }                                                                          \
  } while (0)

std::vector<uint8_t> bytes(std::initializer_list<int> list) {
  std::vector<uint8_t> out;
  for (int v : list) out.push_back(static_cast<uint8_t>(v));
  return out;
}

std::vector<uint8_t> xor_password(const std::vector<uint8_t> &plain) {
  static const uint8_t KEY[8] = {'p', 'a', 's', 's', 'w', 'o', 'r', 'd'};
  std::vector<uint8_t> out(plain.size());
  for (size_t i = 0; i < plain.size(); ++i) out[i] = plain[i] ^ KEY[i & 7];
  return out;
}

// Construye una trama de 48 bytes con el formato documentado (big-endian).
std::vector<uint8_t> make_48(uint8_t header, uint8_t mode, uint8_t target_raw,
                             uint8_t level, uint8_t error_raw,
                             uint8_t motherboard, uint8_t temp_unit,
                             uint8_t error_aa55_byte4 = 0, bool fahrenheit = false) {
  std::vector<uint8_t> d(48, 0);
  d[0] = 0xAA;
  d[1] = header;
  d[2] = 0x01;
  d[3] = 0x01;  // encendido
  d[4] = error_aa55_byte4;
  d[5] = 0x03;  // calentando
  // altitud 123.4 m -> 1234 = 0x04D2
  d[6] = 0x04;
  d[7] = 0xD2;
  d[8] = mode;
  d[9] = target_raw;
  d[10] = level;
  // voltaje 12.5 V -> 125 = 0x007D
  d[11] = 0x00;
  d[12] = 0x7D;
  // temperatura de carcasa 80 C -> 0x0050
  d[13] = 0x00;
  d[14] = 0x50;
  d[17] = 0xF0;  // marcador de cuatro niveles
  // temperatura ambiente 21.5 C -> 215 = 0x00D7
  d[32] = 0x00;
  d[33] = 0xD7;
  d[27] = fahrenheit ? 0x01 : temp_unit;
  d[35] = error_raw;
  d[44] = motherboard;
  return d;
}

void test_commands() {
  CHECK_EQ(vevor::to_hex(vevor::build_command(vevor::CMD_GET_STATUS, 0, 1234)),
           std::string("AA 55 0C 22 01 00 00 2F"));
  CHECK_EQ(vevor::to_hex(vevor::build_command(vevor::CMD_SET_POWER, 1, 1234)),
           std::string("AA 55 0C 22 03 01 00 32"));
  CHECK_EQ(vevor::to_hex(vevor::build_command(vevor::CMD_SET_POWER, 0, 1234)),
           std::string("AA 55 0C 22 03 00 00 31"));
  CHECK_EQ(vevor::to_hex(vevor::build_command(vevor::CMD_SET_MODE, 1, 1234)),
           std::string("AA 55 0C 22 02 01 00 31"));
  CHECK_EQ(vevor::to_hex(vevor::build_command(vevor::CMD_SET_MODE, 2, 1234)),
           std::string("AA 55 0C 22 02 02 00 32"));
  // 0x0C + 0x22 + 0x04 + 0x05 + 0x00 = 0x37; con 0x16 = 0x48.
  CHECK_EQ(vevor::to_hex(vevor::build_command(vevor::CMD_SET_PARAMETER, 5, 1234)),
           std::string("AA 55 0C 22 04 05 00 37"));
  CHECK_EQ(vevor::to_hex(vevor::build_command(vevor::CMD_SET_PARAMETER, 22, 1234)),
           std::string("AA 55 0C 22 04 16 00 48"));
  // Sincronizar hora: 1234 minutos = 0x04D2 -> LO=D2, HI=04.
  CHECK_EQ(vevor::to_hex(vevor::build_command(vevor::CMD_SET_CURRENT_TIME, 1234, 1234)),
           std::string("AA 55 0C 22 0A D2 04 0E"));
  // PIN personalizado 5678 -> HI=0x38, LO=0x4E; checksum 0x38+0x4E+0x01 = 0x87.
  CHECK_EQ(vevor::to_hex(vevor::build_command(vevor::CMD_GET_STATUS, 0, 5678)),
           std::string("AA 55 38 4E 01 00 00 87"));
  CHECK_EQ(vevor::to_hex(vevor::build_command(vevor::CMD_GET_STATUS, 0, 0)),
           std::string("AA 55 00 00 01 00 00 01"));
  CHECK_EQ(vevor::to_hex(vevor::build_command(vevor::CMD_GET_STATUS, 0, 9999)),
           std::string("AA 55 63 63 01 00 00 C7"));
  // PIN fuera de rango: se limita a 9999 (no desborda los bytes).
  CHECK_EQ(vevor::to_hex(vevor::build_command(vevor::CMD_GET_STATUS, 0, 15000)),
           std::string("AA 55 63 63 01 00 00 C7"));
  // Argumento de 16 bits: 300 = 0x012C -> LO=2C, HI=01; checksum = 0x5F.
  CHECK_EQ(vevor::to_hex(vevor::build_command(vevor::CMD_SET_PARAMETER, 300, 1234)),
           std::string("AA 55 0C 22 04 2C 01 5F"));
  // Ejemplos de la documentación: 12:30 = 750 min = 0x02EE; 72 F = 0x48.
  CHECK_EQ(vevor::to_hex(vevor::build_command(vevor::CMD_SET_CURRENT_TIME, 750, 1234)),
           std::string("AA 55 0C 22 0A EE 02 28"));
  CHECK_EQ(vevor::to_hex(vevor::build_command(vevor::CMD_SET_PARAMETER, 72, 1234)),
           std::string("AA 55 0C 22 04 48 00 7A"));
  CHECK_EQ(vevor::to_hex(bytes({})), std::string(""));
  CHECK(vevor::to_hex(bytes({0x00, 0x0F, 0xFF})) == "00 0F FF");
}

void test_legacy_aa55() {
  // Trama clásica AA55 de 20 bytes, modo Nivel.
  auto f = bytes({0xAA, 0x55, 0x01, 0x01, 0x00, 0x03, 0x5E, 0x01, 0x01, 0x06,
                  0x05, 0x7C, 0x00, 0x55, 0x00, 0x15, 0x00, 0x00, 0x00, 0x00});
  Status st;
  CHECK(vevor::parse_frame(f, st));
  CHECK(st.protocol == Protocol::AA55);
  CHECK(!st.extended);
  CHECK_EQ(static_cast<int>(st.response_cmd), 1);
  CHECK(st.power);
  CHECK_EQ(static_cast<int>(st.run_step), 3);
  CHECK_EQ(static_cast<int>(st.error_code), 0);
  CHECK(st.error_family == ErrorFamily::AA55);
  CHECK_EQ(static_cast<int>(st.mode), 1);
  CHECK_EQ(static_cast<int>(st.level), 6);
  CHECK_EQ(static_cast<int>(st.target_temp_c), 0);
  CHECK(std::fabs(st.altitude - 350.0f) < 0.001f);
  CHECK(std::fabs(st.voltage - 12.4f) < 0.001f);
  CHECK(std::fabs(st.body_temp - 85.0f) < 0.001f);
  CHECK(std::fabs(st.room_temp - 21.0f) < 0.001f);
  CHECK_EQ(static_cast<int>(st.temp_unit), 0);
  CHECK_EQ(static_cast<int>(st.motherboard), 0);
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Sin errores"));
  CHECK_EQ(std::string(vevor::run_step_text(st.power, st.run_step)), std::string("Calentando"));
  CHECK_EQ(std::string(vevor::protocol_name(st.protocol)), std::string("AA55 clásico"));
  CHECK(vevor::mode_option_text(st.mode) != nullptr);
  CHECK_EQ(std::string(vevor::mode_option_text(st.mode)), std::string("Nivel"));

  // Trama de 18 bytes (mínimo documentado), modo Termostato, temperaturas
  // negativas y error 9. El byte 10 es el nivel activo cero-based (2 -> nivel 3).
  auto neg = bytes({0xAA, 0x55, 0x01, 0x01, 0x09, 0x02, 0xE8, 0x03, 0x02, 23,
                    2, 0x82, 0x00, 0xFE, 0xFF, 0xFB, 0xFF, 0x00});
  CHECK(vevor::parse_frame(neg, st));
  CHECK(st.protocol == Protocol::AA55);
  CHECK(st.power);
  CHECK_EQ(static_cast<int>(st.run_step), 2);
  CHECK_EQ(static_cast<int>(st.mode), 2);
  CHECK_EQ(static_cast<int>(st.target_temp_c), 23);
  CHECK_EQ(static_cast<int>(st.level), 3);
  CHECK_EQ(static_cast<int>(st.error_code), 9);
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Sobrecalentamiento"));
  CHECK_EQ(std::string(vevor::run_step_text(st.power, st.run_step)), std::string("Ignición"));
  CHECK_EQ(std::string(vevor::mode_option_text(st.mode)), std::string("Termostato"));
  CHECK(std::fabs(st.altitude - 1000.0f) < 0.001f);
  CHECK(std::fabs(st.voltage - 13.0f) < 0.001f);
  CHECK(std::fabs(st.body_temp + 2.0f) < 0.001f);
  CHECK(std::fabs(st.room_temp + 5.0f) < 0.001f);
  CHECK(std::fabs(st.target_raw - 23.0f) < 0.001f);

  // Modo manual (3): nivel activo = byte 10 + 1 (9 -> 10); d[9] se ignora como nivel.
  auto manual = bytes({0xAA, 0x55, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0,
                       9, 0x78, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00});
  CHECK(vevor::parse_frame(manual, st));
  CHECK(!st.power);
  CHECK_EQ(static_cast<int>(st.mode), 3);
  CHECK_EQ(static_cast<int>(st.level), 10);
  CHECK_EQ(static_cast<int>(st.target_temp_c), 0);
  CHECK_EQ(std::string(vevor::mode_option_text(st.mode)), std::string("Nivel"));
  CHECK_EQ(std::string(vevor::run_step_text(st.power, st.run_step)), std::string("Apagado"));

  // Clamping del nivel en modo Nivel (d[9]=0 -> 1; d[9]=15 -> 10).
  auto low = f;
  low[9] = 0;
  CHECK(vevor::parse_frame(low, st));
  CHECK_EQ(static_cast<int>(st.level), 1);
  auto high = f;
  high[9] = 15;
  CHECK(vevor::parse_frame(high, st));
  CHECK_EQ(static_cast<int>(st.level), 10);

  // 48 bytes con una cabecera que no pertenece a la familia AA: no es válida.
  auto bad48 = std::vector<uint8_t>(48, 0);
  bad48[0] = 0xAA;
  bad48[1] = 0x77;
  CHECK(!vevor::parse_frame(bad48, st));
  CHECK(st.protocol == Protocol::UNKNOWN);

  // Longitudes no soportadas.
  auto too_long = f;
  too_long.push_back(0x00);
  CHECK(!vevor::parse_frame(too_long, st));
  auto too_short = f;
  too_short.resize(17);
  CHECK(!vevor::parse_frame(too_short, st));
  CHECK(!vevor::parse_frame(bytes({}), st));
  CHECK(!vevor::parse_frame(bytes({0xAA, 0x66, 0x01, 0x01}), st));
}

void test_legacy_aa66() {
  // Trama clásica AA66 de 20 bytes, modo Termostato, error 5 en el byte 17.
  // El byte 4 (9) debe ignorarse en AA66.
  auto f = bytes({0xAA, 0x66, 0x01, 0x01, 0x09, 0x03, 0x5E, 0x01, 0x02, 22,
                  3, 0x7E, 0x00, 0x50, 0x00, 0x14, 0x00, 0x05, 0x00, 0x00});
  Status st;
  CHECK(vevor::parse_frame(f, st));
  CHECK(st.protocol == Protocol::AA66);
  CHECK(!st.extended);
  CHECK(st.power);
  CHECK_EQ(static_cast<int>(st.run_step), 3);
  CHECK_EQ(static_cast<int>(st.mode), 2);
  CHECK_EQ(static_cast<int>(st.target_temp_c), 22);
  CHECK_EQ(static_cast<int>(st.level), 4);
  CHECK_EQ(static_cast<int>(st.error_code), 5);
  CHECK(st.error_family == ErrorFamily::AA66);
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Sobrecalentamiento"));
  CHECK_EQ(std::string(vevor::protocol_name(st.protocol)), std::string("AA66 clásico"));
  CHECK(std::fabs(st.altitude - 350.0f) < 0.001f);
  CHECK(std::fabs(st.voltage - 12.6f) < 0.001f);
  CHECK(std::fabs(st.body_temp - 80.0f) < 0.001f);
  CHECK(std::fabs(st.room_temp - 20.0f) < 0.001f);
  CHECK_EQ(static_cast<int>(st.temp_unit), 0);

  // Modo Nivel: d[9] es el nivel, con clamping 1..10.
  auto level = f;
  level[8] = 0x01;
  level[9] = 8;
  level[10] = 0;
  level[17] = 0x00;
  CHECK(vevor::parse_frame(level, st));
  CHECK_EQ(static_cast<int>(st.level), 8);
  CHECK_EQ(static_cast<int>(st.target_temp_c), 0);
  CHECK_EQ(static_cast<int>(st.error_code), 0);
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Sin errores"));

  // Error de otra familia (raw >> 6 != 0): no se aplica la tabla AA66.
  auto other_family = f;
  other_family[17] = 0x45;  // 0b01'000101 -> familia JW, código 5
  CHECK(vevor::parse_frame(other_family, st));
  CHECK_EQ(static_cast<int>(st.error_code), 5);
  CHECK(st.error_family == ErrorFamily::OTHER);
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Código de error desconocido"));

  // Modo termostato con nivel activo fuera de rango: byte 10 = 250 -> clamp 10.
  auto clamp = f;
  clamp[10] = 250;
  clamp[9] = 50;  // se limita a 36 C
  clamp[17] = 0x00;
  CHECK(vevor::parse_frame(clamp, st));
  CHECK_EQ(static_cast<int>(st.level), 10);
  CHECK_EQ(static_cast<int>(st.target_temp_c), 36);

  // Faltan bytes para el error (17 bytes): no válida.
  auto short_frame = f;
  short_frame.resize(17);
  CHECK(!vevor::parse_frame(short_frame, st));
}

void test_extended_plain() {
  // --- AA66 de 48 bytes sin cifrar, en Celsius, modo Termostato ---
  auto f = make_48(0x66, 2, 24, 6, 0, 0, 0);
  Status st;
  CHECK(vevor::parse_frame(f, st));
  CHECK(st.protocol == Protocol::AA66_48);
  CHECK(st.extended);
  CHECK_EQ(static_cast<int>(st.response_cmd), 1);
  CHECK(st.power);
  CHECK_EQ(static_cast<int>(st.run_step), 3);
  CHECK_EQ(static_cast<int>(st.mode), 2);
  CHECK_EQ(static_cast<int>(st.target_temp_c), 24);
  CHECK_EQ(static_cast<int>(st.level), 6);
  CHECK(std::fabs(st.altitude - 123.4f) < 0.001f);
  CHECK(std::fabs(st.voltage - 12.5f) < 0.001f);
  CHECK(std::fabs(st.body_temp - 80.0f) < 0.001f);
  CHECK(std::fabs(st.room_temp - 21.5f) < 0.001f);
  CHECK_EQ(static_cast<int>(st.temp_unit), 0);
  CHECK_EQ(static_cast<int>(st.error_code), 0);
  CHECK(st.error_family == ErrorFamily::AA66);
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Sin errores"));
  CHECK_EQ(std::string(vevor::protocol_name(st.protocol)), std::string("AA66 48 bytes"));

  // --- AA66 de 48 bytes sin cifrar, en Fahrenheit (byte 27 = 1) ---
  auto f_f = make_48(0x66, 2, 72, 4, 0, 0, 0, 0, true);
  CHECK(vevor::parse_frame(f_f, st));
  CHECK(st.protocol == Protocol::AA66_48);
  CHECK_EQ(static_cast<int>(st.temp_unit), 1);
  CHECK_EQ(static_cast<int>(st.target_temp_c), 22);  // 72 F = 22.2 C

  f_f[9] = 75;  // 75 F = 23.9 C -> 24
  CHECK(vevor::parse_frame(f_f, st));
  CHECK_EQ(static_cast<int>(st.target_temp_c), 24);

  f_f[9] = 45;  // 45 F = 7.2 C -> se limita a 8 C
  CHECK(vevor::parse_frame(f_f, st));
  CHECK_EQ(static_cast<int>(st.target_temp_c), 8);

  f_f[9] = 200;  // 200 F = 93.3 C -> se limita a 36 C
  CHECK(vevor::parse_frame(f_f, st));
  CHECK_EQ(static_cast<int>(st.target_temp_c), 36);

  // Límites de nivel y errores en AA66 de 48 bytes.
  auto f_err = make_48(0x66, 1, 0, 15, 11, 0, 0);
  CHECK(vevor::parse_frame(f_err, st));
  CHECK_EQ(static_cast<int>(st.level), 10);
  CHECK_EQ(static_cast<int>(st.error_code), 11);
  CHECK(st.error_family == ErrorFamily::AA66);
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Advertencia de CO"));
  CHECK_EQ(static_cast<int>(st.target_temp_c), 0);

  f_err[10] = 0;
  CHECK(vevor::parse_frame(f_err, st));
  CHECK_EQ(static_cast<int>(st.level), 1);

  // Error de familia desconocida (bits 6-7 distintos de 0).
  auto f_other = make_48(0x66, 1, 0, 3, 0x42, 0, 0);
  CHECK(vevor::parse_frame(f_other, st));
  CHECK_EQ(static_cast<int>(st.error_code), 2);
  CHECK(st.error_family == ErrorFamily::OTHER);
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Código de error desconocido"));

  // --- AA66 con motherboard_version == 6: tabla TWX, código completo ---
  auto f_twx = make_48(0x66, 2, 22, 5, 9, 6, 0);
  CHECK(vevor::parse_frame(f_twx, st));
  CHECK_EQ(static_cast<int>(st.motherboard), 6);
  CHECK_EQ(static_cast<int>(st.error_code), 9);
  CHECK(st.error_family == ErrorFamily::TWX);
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Anomalía de la bujía de encendido"));

  f_twx[35] = 11;
  CHECK(vevor::parse_frame(f_twx, st));
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Anomalía del sensor de temperatura del calefactor"));

  f_twx[35] = 8;
  CHECK(vevor::parse_frame(f_twx, st));
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Anomalía del ventilador"));

  // --- AA55 de 48 bytes sin cifrar (error en byte 4, sin unidad de temperatura) ---
  auto a55 = make_48(0x55, 1, 0, 7, 0, 0, 0, 3, true);  // byte 27 = 1 debe ignorarse
  a55[35] = 0x22;  // basura: en AA55 no es el byte de error
  a55[32] = 0x00;
  a55[33] = 183;  // 18.3 C
  a55[13] = 0xFF;
  a55[14] = 0xF6;  // -10 C
  CHECK(vevor::parse_frame(a55, st));
  CHECK(st.protocol == Protocol::AA55_48);
  CHECK(st.extended);
  CHECK_EQ(static_cast<int>(st.temp_unit), 0);
  CHECK_EQ(static_cast<int>(st.error_code), 3);
  CHECK(st.error_family == ErrorFamily::AA55);
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Voltaje de alimentación fuera de rango"));
  CHECK_EQ(static_cast<int>(st.level), 7);
  CHECK_EQ(static_cast<int>(st.target_temp_c), 0);
  CHECK(std::fabs(st.room_temp - 18.3f) < 0.001f);
  CHECK(std::fabs(st.body_temp + 10.0f) < 0.001f);

  // AA55 con motherboard 6: el byte 4 sigue siendo el código, pero la tabla es TWX.
  auto a55_twx = a55;
  a55_twx[44] = 6;
  a55_twx[4] = 7;
  CHECK(vevor::parse_frame(a55_twx, st));
  CHECK(st.error_family == ErrorFamily::TWX);
  CHECK_EQ(static_cast<int>(st.error_code), 7);
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Anomalía de la bomba de aceite"));

  // AA55 con byte 4 = 50 (batería baja) y con byte 4 = 99 (desconocido).
  auto a55_low = a55;
  a55_low[4] = 50;
  CHECK(vevor::parse_frame(a55_low, st));
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Batería baja"));
  a55_low[4] = 99;
  CHECK(vevor::parse_frame(a55_low, st));
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Código de error desconocido"));

  // Tramas de 48 bytes inválidas.
  auto junk = std::vector<uint8_t>(48, 0x5A);
  CHECK(!vevor::parse_frame(junk, st));
  CHECK(st.protocol == Protocol::UNKNOWN);
  CHECK(!vevor::parse_frame(std::vector<uint8_t>(47, 0), st));
  CHECK(!vevor::parse_frame(std::vector<uint8_t>(49, 0), st));
}

void test_extended_encrypted() {
  // --- AA55 cifrado XOR (48 bytes), modo Termostato ---
  auto plain55 = make_48(0x55, 2, 25, 5, 0, 0, 0, 4);
  plain55[27] = 1;  // en AA55 no aplica °F
  Status st;
  auto enc55 = xor_password(plain55);
  CHECK(enc55[0] == 0xDA && enc55[1] == 0x34);  // AA 55 ^ "pa"
  CHECK(vevor::parse_frame(enc55, st));
  CHECK(st.protocol == Protocol::AA55_XOR);
  CHECK(st.extended);
  CHECK_EQ(static_cast<int>(st.error_code), 4);
  CHECK(st.error_family == ErrorFamily::AA55);
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Fallo del sensor de salida"));
  CHECK_EQ(static_cast<int>(st.level), 5);
  CHECK_EQ(static_cast<int>(st.target_temp_c), 25);
  CHECK_EQ(static_cast<int>(st.temp_unit), 0);
  CHECK(std::fabs(st.room_temp - 21.5f) < 0.001f);
  CHECK_EQ(std::string(vevor::protocol_name(st.protocol)), std::string("AA55 cifrado XOR"));

  // AA55 cifrado: temperatura objetivo fuera de rango se limita a 8..36 C.
  auto plain55_hi = plain55;
  plain55_hi[9] = 50;
  CHECK(vevor::parse_frame(xor_password(plain55_hi), st));
  CHECK_EQ(static_cast<int>(st.target_temp_c), 36);
  plain55_hi[9] = 2;
  CHECK(vevor::parse_frame(xor_password(plain55_hi), st));
  CHECK_EQ(static_cast<int>(st.target_temp_c), 8);

  // AA55 cifrado con motherboard 6: tabla TWX.
  auto plain55_twx = plain55;
  plain55_twx[44] = 6;
  plain55_twx[4] = 2;
  CHECK(vevor::parse_frame(xor_password(plain55_twx), st));
  CHECK(st.error_family == ErrorFamily::TWX);
  CHECK_EQ(static_cast<int>(st.error_code), 2);
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Sin combustible, apagado"));

  // --- AA66 cifrado XOR (48 bytes), en Fahrenheit ---
  auto plain66 = make_48(0x66, 2, 75, 6, 3, 0, 0, 0, true);
  auto enc66 = xor_password(plain66);
  CHECK(enc66[0] == 0xDA && enc66[1] == 0x07);  // AA 66 ^ "pa"
  CHECK(vevor::parse_frame(enc66, st));
  CHECK(st.protocol == Protocol::AA66_XOR);
  CHECK(st.extended);
  CHECK_EQ(static_cast<int>(st.temp_unit), 1);
  CHECK_EQ(static_cast<int>(st.target_temp_c), 24);  // 75 F -> 23.9 C -> 24
  CHECK_EQ(static_cast<int>(st.level), 6);
  CHECK_EQ(static_cast<int>(st.error_code), 3);
  CHECK(st.error_family == ErrorFamily::AA66);
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Fallo de la unidad de encendido"));
  CHECK_EQ(std::string(vevor::protocol_name(st.protocol)), std::string("AA66 cifrado XOR"));

  // AA66 cifrado en Celsius.
  auto plain66_c = make_48(0x66, 2, 21, 3, 0, 0, 0);
  CHECK(vevor::parse_frame(xor_password(plain66_c), st));
  CHECK_EQ(static_cast<int>(st.temp_unit), 0);
  CHECK_EQ(static_cast<int>(st.target_temp_c), 21);

  // AA66 cifrado con motherboard 6: TWX con código completo.
  auto plain66_twx = make_48(0x66, 2, 20, 5, 10, 6, 0);
  CHECK(vevor::parse_frame(xor_password(plain66_twx), st));
  CHECK_EQ(static_cast<int>(st.motherboard), 6);
  CHECK_EQ(static_cast<int>(st.error_code), 10);
  CHECK(st.error_family == ErrorFamily::TWX);
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Protección de sobrecalentamiento"));

  // Cifrado incorrecto (clave distinta): no debe detectarse como trama válida.
  auto wrong = enc66;
  wrong[0] ^= 0x01;
  CHECK(!vevor::parse_frame(wrong, st));
  CHECK(st.protocol == Protocol::UNKNOWN);

  // Temperaturas negativas en trama de 48 bytes (carcasa y ambiente).
  auto cold = make_48(0x66, 2, 20, 4, 0, 0, 0);
  cold[13] = 0xFF;
  cold[14] = 0xF6;  // -10 C
  cold[32] = 0xFF;
  cold[33] = 0xC9;  // -55 -> -5.5 C
  CHECK(vevor::parse_frame(xor_password(cold), st));
  CHECK(std::fabs(st.body_temp + 10.0f) < 0.001f);
  CHECK(std::fabs(st.room_temp + 5.5f) < 0.001f);
}

void test_error_tables_and_texts() {
  Status st;
  st.error_code = 0;
  st.error_family = ErrorFamily::AA55;
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Sin errores"));
  st.error_family = ErrorFamily::AA66;
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Sin errores"));
  st.error_family = ErrorFamily::TWX;
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Sin errores"));
  st.error_family = ErrorFamily::NONE;
  CHECK_EQ(std::string(vevor::error_text(st)), std::string("Sin errores"));

  // Códigos AA55 1..11 y 50; el 12 no está documentado.
  st.error_family = ErrorFamily::AA55;
  const char *aa55_1 = vevor::error_text((st.error_code = 1, st));
  CHECK(std::string(aa55_1) == "Fallo de arranque");
  CHECK(std::string(vevor::error_text((st.error_code = 2, st))) == "Falta de combustible");
  CHECK(std::string(vevor::error_text((st.error_code = 3, st))) == "Voltaje de alimentación fuera de rango");
  CHECK(std::string(vevor::error_text((st.error_code = 4, st))) == "Fallo del sensor de salida");
  CHECK(std::string(vevor::error_text((st.error_code = 5, st))) == "Fallo del sensor de entrada");
  CHECK(std::string(vevor::error_text((st.error_code = 6, st))) == "Fallo de la bomba de impulsos");
  CHECK(std::string(vevor::error_text((st.error_code = 7, st))) == "Fallo del ventilador");
  CHECK(std::string(vevor::error_text((st.error_code = 8, st))) == "Fallo de la unidad de encendido");
  CHECK(std::string(vevor::error_text((st.error_code = 9, st))) == "Sobrecalentamiento");
  CHECK(std::string(vevor::error_text((st.error_code = 10, st))) == "Fallo del sensor de sobrecalentamiento");
  CHECK(std::string(vevor::error_text((st.error_code = 11, st))) == "Alarma de CO");
  CHECK(std::string(vevor::error_text((st.error_code = 50, st))) == "Batería baja");
  CHECK(std::string(vevor::error_text((st.error_code = 12, st))) == "Código de error desconocido");

  // Códigos AA66 1..11; el 12 no está documentado.
  st.error_family = ErrorFamily::AA66;
  CHECK(std::string(vevor::error_text((st.error_code = 1, st))) == "Fallo de voltaje");
  CHECK(std::string(vevor::error_text((st.error_code = 2, st))) == "Batería baja");
  CHECK(std::string(vevor::error_text((st.error_code = 3, st))) == "Fallo de la unidad de encendido");
  CHECK(std::string(vevor::error_text((st.error_code = 4, st))) == "Fallo de la bomba de combustible");
  CHECK(std::string(vevor::error_text((st.error_code = 5, st))) == "Sobrecalentamiento");
  CHECK(std::string(vevor::error_text((st.error_code = 6, st))) == "Fallo del ventilador");
  CHECK(std::string(vevor::error_text((st.error_code = 7, st))) == "Fallo del sensor de aire de admisión");
  CHECK(std::string(vevor::error_text((st.error_code = 8, st))) == "Falta de combustible / apagado de llama");
  CHECK(std::string(vevor::error_text((st.error_code = 9, st))) == "Fallo del sensor de sobrecalentamiento");
  CHECK(std::string(vevor::error_text((st.error_code = 10, st))) == "Fallo en el segundo arranque");
  CHECK(std::string(vevor::error_text((st.error_code = 11, st))) == "Advertencia de CO");
  CHECK(std::string(vevor::error_text((st.error_code = 12, st))) == "Código de error desconocido");

  // Códigos TWX 1..4, 6..11; el 5 no está documentado.
  st.error_family = ErrorFamily::TWX;
  CHECK(std::string(vevor::error_text((st.error_code = 1, st))) == "Fallo de arranque");
  CHECK(std::string(vevor::error_text((st.error_code = 2, st))) == "Sin combustible, apagado");
  CHECK(std::string(vevor::error_text((st.error_code = 3, st))) == "Anomalía de voltaje");
  CHECK(std::string(vevor::error_text((st.error_code = 4, st))) == "Anomalía del sensor de escape");
  CHECK(std::string(vevor::error_text((st.error_code = 6, st))) == "Anomalía del sensor de admisión");
  CHECK(std::string(vevor::error_text((st.error_code = 7, st))) == "Anomalía de la bomba de aceite");
  CHECK(std::string(vevor::error_text((st.error_code = 8, st))) == "Anomalía del ventilador");
  CHECK(std::string(vevor::error_text((st.error_code = 9, st))) == "Anomalía de la bujía de encendido");
  CHECK(std::string(vevor::error_text((st.error_code = 10, st))) == "Protección de sobrecalentamiento");
  CHECK(std::string(vevor::error_text((st.error_code = 11, st))) == "Anomalía del sensor de temperatura del calefactor");
  CHECK(std::string(vevor::error_text((st.error_code = 5, st))) == "Código de error desconocido");
  CHECK(std::string(vevor::error_text((st.error_code = 12, st))) == "Código de error desconocido");
  st.error_family = ErrorFamily::OTHER;
  st.error_code = 5;
  CHECK(std::string(vevor::error_text(st)) == "Código de error desconocido");

  // Textos de estado de marcha.
  CHECK(std::string(vevor::run_step_text(false, 0)) == "Apagado");
  CHECK(std::string(vevor::run_step_text(true, 0)) == "En espera");
  CHECK(std::string(vevor::run_step_text(true, 1)) == "Autotest");
  CHECK(std::string(vevor::run_step_text(true, 2)) == "Ignición");
  CHECK(std::string(vevor::run_step_text(true, 3)) == "Calentando");
  CHECK(std::string(vevor::run_step_text(true, 4)) == "Enfriando");
  CHECK(std::string(vevor::run_step_text(true, 5)) == "Standby");
  CHECK(std::string(vevor::run_step_text(true, 6)) == "Ventilación");
  CHECK(std::string(vevor::run_step_text(true, 99)) == "Desconocido");

  // Textos de modo.
  CHECK(vevor::mode_option_text(0) == nullptr);
  CHECK(std::string(vevor::mode_option_text(1)) == "Nivel");
  CHECK(std::string(vevor::mode_option_text(2)) == "Termostato");
  CHECK(std::string(vevor::mode_option_text(3)) == "Nivel");
  CHECK(vevor::mode_option_text(4) == nullptr);
  CHECK(std::string(vevor::protocol_name(Protocol::UNKNOWN)) == "Detectando…");
}

}  // namespace

int main() {
  test_commands();
  test_legacy_aa55();
  test_legacy_aa66();
  test_extended_plain();
  test_extended_encrypted();
  test_error_tables_and_texts();

  if (g_failures == 0) {
    std::cout << "OK: " << g_checks << " comprobaciones superadas.\n";
    return 0;
  }
  std::cerr << "FALLOS: " << g_failures << " de " << g_checks << " comprobaciones.\n";
  return 1;
}
