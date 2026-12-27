#pragma once
// -----------------------------------------------------------------------------
// vevor_heater.h
//
// Utilidades de protocolo para calefactores diésel VEVOR / AirHeaterBLE por BLE.
// Soporta las cuatro variantes de la familia AA:
//   - AA55 clásico (notificación de 18-20 bytes, sin cifrar)
//   - AA66 clásico (notificación de 20 bytes, sin cifrar)
//   - AA55 cifrado XOR (notificación de 48 bytes, clave "password")
//   - AA66 cifrado XOR (notificación de 48 bytes, clave "password")
//   - Tramas de 48 bytes sin cifrar con cabecera AA 55 / AA 66
//
// Los comandos son SIEMPRE 8 bytes AA 55 sin cifrar:
//   AA 55 PIN_HI PIN_LO CMD ARG_LO ARG_HI CHECKSUM
//   PIN_HI = PIN / 100, PIN_LO = PIN % 100 (PIN por defecto 1234 -> 0C 22)
//   CHECKSUM = (PIN_HI + PIN_LO + CMD + ARG_LO + ARG_HI) & 0xFF
//
// Solo depende de la biblioteca estándar de C++ (sin dependencias de ESPHome),
// por lo que se puede incluir directamente desde el YAML con `includes:`.
//
// Fuentes principales del protocolo:
//   - https://github.com/Spettacolo83/homeassistant-diesel-heater (docs/protocols)
//   - https://github.com/spin877/Bruciatore_BLE
//   - https://github.com/atholbro/esp32-vevor-ble
// -----------------------------------------------------------------------------

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace vevor {

// --- Comandos -----------------------------------------------------------------
constexpr uint8_t CMD_GET_STATUS = 0x01;       // Ping / solicitar estado (arg 0)
constexpr uint8_t CMD_SET_MODE = 0x02;         // 1 = Nivel, 2 = Termostato
constexpr uint8_t CMD_SET_POWER = 0x03;        // 0 = apagar, 1 = encender
constexpr uint8_t CMD_SET_PARAMETER = 0x04;    // nivel 1-10 o temperatura 8-36
constexpr uint8_t CMD_SET_CURRENT_TIME = 0x0A; // minutos desde medianoche

// --- Modos de funcionamiento ---------------------------------------------------
constexpr uint8_t MODE_LEVEL = 1;
constexpr uint8_t MODE_THERMO = 2;
constexpr uint8_t MODE_MANUAL = 3;

// --- Límites -------------------------------------------------------------------
constexpr uint8_t MIN_LEVEL = 1;
constexpr uint8_t MAX_LEVEL = 10;
constexpr uint8_t MIN_TEMP_C = 8;
constexpr uint8_t MAX_TEMP_C = 36;

// --- Protocolos ----------------------------------------------------------------
enum class Protocol : uint8_t {
  UNKNOWN = 0,
  AA55,      // clásico sin cifrar, 18-20 bytes
  AA66,      // clásico sin cifrar, 20 bytes
  AA55_XOR,  // 48 bytes cifrados XOR, cabecera interior AA 55
  AA66_XOR,  // 48 bytes cifrados XOR, cabecera interior AA 66
  AA55_48,   // 48 bytes sin cifrar, cabecera AA 55
  AA66_48,   // 48 bytes sin cifrar, cabecera AA 66
};

enum class ErrorFamily : uint8_t {
  NONE = 0,
  AA55,   // tabla de errores AA55 (AirHeaterBLE errtext)
  AA66,   // tabla de errores AA66 (AirHeaterBLE errtext1)
  TWX,    // placa con motherboard_version == 6
  OTHER,  // familia AA66 no reconocida
};

struct Status {
  Protocol protocol = Protocol::UNKNOWN;
  uint8_t response_cmd = 0;
  bool power = false;
  uint8_t run_step = 0;
  uint8_t error_code = 0;
  ErrorFamily error_family = ErrorFamily::NONE;
  uint8_t mode = 0;
  uint8_t level = 0;          // nivel objetivo (modo Nivel) o nivel activo (1-10)
  uint8_t target_temp_c = 0;  // temperatura objetivo en °C (válida si mode == 2)
  uint8_t target_raw = 0;     // byte 9 tal cual lo envía el calefactor
  float room_temp = 0.0f;     // °C
  float body_temp = 0.0f;     // °C (carcasa / cuerpo del calefactor)
  float voltage = 0.0f;       // V
  float altitude = 0.0f;      // m
  uint8_t temp_unit = 0;      // 0 = °C, 1 = °F (solo tramas de 48 bytes AA66)
  uint8_t motherboard = 0;    // byte 44 en tramas de 48 bytes (0 si no aplica)
  bool extended = false;      // true si la trama era de 48 bytes
};

// --- Utilidades ----------------------------------------------------------------
inline uint8_t clamp_u8(int value, int lo, int hi) {
  if (value < lo) return static_cast<uint8_t>(lo);
  if (value > hi) return static_cast<uint8_t>(hi);
  return static_cast<uint8_t>(value);
}

inline uint16_t u16_le(const std::vector<uint8_t> &d, size_t i) {
  return static_cast<uint16_t>(d[i]) | (static_cast<uint16_t>(d[i + 1]) << 8);
}

inline int16_t s16_le(const std::vector<uint8_t> &d, size_t i) {
  return static_cast<int16_t>(u16_le(d, i));
}

inline uint16_t u16_be(const std::vector<uint8_t> &d, size_t i) {
  return (static_cast<uint16_t>(d[i]) << 8) | static_cast<uint16_t>(d[i + 1]);
}

inline int16_t s16_be(const std::vector<uint8_t> &d, size_t i) {
  return static_cast<int16_t>(u16_be(d, i));
}

// Construye un comando AA55 de 8 bytes. `pin` es el PIN numérico (0-9999).
inline std::vector<uint8_t> build_command(uint8_t command, uint16_t argument, uint16_t pin) {
  if (pin > 9999) pin = 9999;
  const uint8_t pin_hi = static_cast<uint8_t>(pin / 100);
  const uint8_t pin_lo = static_cast<uint8_t>(pin % 100);
  const uint8_t arg_lo = static_cast<uint8_t>(argument & 0xFF);
  const uint8_t arg_hi = static_cast<uint8_t>((argument >> 8) & 0xFF);
  const uint8_t checksum =
      static_cast<uint8_t>((pin_hi + pin_lo + command + arg_lo + arg_hi) & 0xFF);
  return {0xAA, 0x55, pin_hi, pin_lo, command, arg_lo, arg_hi, checksum};
}

// Convierte bytes a "AA 55 0C 22 ..." para diagnóstico.
inline std::string to_hex(const std::vector<uint8_t> &data) {
  static const char *HEX = "0123456789ABCDEF";
  std::string out;
  out.reserve(data.size() * 3);
  for (size_t i = 0; i < data.size(); ++i) {
    if (i != 0) out.push_back(' ');
    out.push_back(HEX[data[i] >> 4]);
    out.push_back(HEX[data[i] & 0x0F]);
  }
  return out;
}

// --- Parseo: tramas clásicas (18-20 bytes, little-endian, temperaturas enteras)
inline bool parse_legacy(const std::vector<uint8_t> &d, bool is_aa66, Status &st) {
  const size_t n = d.size();
  if (is_aa66) {
    if (n < 18 || n > 20) return false;
    if (d[0] != 0xAA || d[1] != 0x66) return false;
  } else {
    if (n < 18 || n > 20) return false;
    if (d[0] != 0xAA || d[1] != 0x55) return false;
  }

  st.protocol = is_aa66 ? Protocol::AA66 : Protocol::AA55;
  st.extended = false;
  st.response_cmd = d[2];
  st.power = d[3] != 0;
  st.run_step = d[5];
  st.altitude = static_cast<float>(u16_le(d, 6));
  st.mode = d[8];
  st.target_raw = d[9];
  st.voltage = static_cast<float>(u16_le(d, 11)) / 10.0f;
  // En las tramas clásicas (AirHeaterBLE "AA66Or55Old") la temperatura de
  // carcasa y la de cabina son grados enteros con signo, no décimas.
  st.body_temp = static_cast<float>(s16_le(d, 13));
  st.room_temp = static_cast<float>(s16_le(d, 15));
  st.temp_unit = 0;  // los protocolos clásicos se interpretan siempre en °C
  st.motherboard = 0;

  if (st.mode == MODE_LEVEL) {
    st.level = clamp_u8(d[9], MIN_LEVEL, MAX_LEVEL);
    st.target_temp_c = 0;
  } else if (st.mode == MODE_THERMO) {
    st.level = clamp_u8(static_cast<int>(d[10]) + 1, MIN_LEVEL, MAX_LEVEL);
    st.target_temp_c = clamp_u8(d[9], MIN_TEMP_C, MAX_TEMP_C);
  } else if (st.mode == MODE_MANUAL) {
    st.level = clamp_u8(static_cast<int>(d[10]) + 1, MIN_LEVEL, MAX_LEVEL);
    st.target_temp_c = 0;
  } else {
    st.level = 0;
    st.target_temp_c = 0;
  }

  if (is_aa66) {
    const uint8_t raw_error = d[17];
    st.error_code = raw_error & 0x3F;
    st.error_family = ((raw_error >> 6) == 0) ? ErrorFamily::AA66 : ErrorFamily::OTHER;
  } else {
    st.error_code = d[4];
    st.error_family = ErrorFamily::AA55;
  }
  return true;
}

// --- Parseo: tramas de 48 bytes (big-endian, temperaturas /10 en cabina) -------
inline bool parse_extended(const std::vector<uint8_t> &raw, Status &st) {
  if (raw.size() != 48) return false;

  Protocol proto = Protocol::UNKNOWN;
  std::vector<uint8_t> decrypted;
  const std::vector<uint8_t> *frame = &raw;

  if (raw[0] == 0xAA && raw[1] == 0x55) {
    proto = Protocol::AA55_48;
  } else if (raw[0] == 0xAA && raw[1] == 0x66) {
    proto = Protocol::AA66_48;
  } else {
    static const uint8_t KEY[8] = {'p', 'a', 's', 's', 'w', 'o', 'r', 'd'};
    decrypted.resize(raw.size());
    for (size_t i = 0; i < raw.size(); ++i) {
      decrypted[i] = raw[i] ^ KEY[i & 7];
    }
    if (decrypted[0] == 0xAA && decrypted[1] == 0x55) {
      proto = Protocol::AA55_XOR;
    } else if (decrypted[0] == 0xAA && decrypted[1] == 0x66) {
      proto = Protocol::AA66_XOR;
    } else {
      return false;
    }
    frame = &decrypted;
  }

  const std::vector<uint8_t> &d = *frame;
  const bool is66 = (proto == Protocol::AA66_XOR || proto == Protocol::AA66_48);

  st.protocol = proto;
  st.extended = true;
  st.response_cmd = d[2];
  st.power = d[3] != 0;
  st.run_step = d[5];
  st.mode = d[8];
  st.target_raw = d[9];
  st.level = clamp_u8(d[10], MIN_LEVEL, MAX_LEVEL);
  st.altitude = static_cast<float>(u16_be(d, 6)) / 10.0f;
  st.voltage = static_cast<float>(u16_be(d, 11)) / 10.0f;
  // La temperatura de carcasa es entera con signo; la de cabina va en décimas.
  st.body_temp = static_cast<float>(s16_be(d, 13));
  st.room_temp = static_cast<float>(s16_be(d, 32)) / 10.0f;
  st.motherboard = d[44];

  if (is66) {
    st.temp_unit = (d[27] == 1) ? 1 : 0;
    const uint8_t raw_error = d[35];
    if (st.motherboard == 6) {
      st.error_code = raw_error;
      st.error_family = ErrorFamily::TWX;
    } else {
      st.error_code = raw_error & 0x3F;
      st.error_family = ((raw_error >> 6) == 0) ? ErrorFamily::AA66 : ErrorFamily::OTHER;
    }
  } else {
    st.temp_unit = 0;  // la familia AA55 no tiene byte de unidad de temperatura
    st.error_code = d[4];
    // Las placas con motherboard_version == 6 usan la tabla de errores TWX
    // (Sunster) también en la familia AA55.
    st.error_family = (st.motherboard == 6) ? ErrorFamily::TWX : ErrorFamily::AA55;
  }

  if (st.mode == MODE_THERMO) {
    int temp_c = static_cast<int>(d[9]);
    if (is66 && st.temp_unit == 1) {
      temp_c = static_cast<int>(lroundf((static_cast<float>(d[9]) - 32.0f) * 5.0f / 9.0f));
    }
    st.target_temp_c = clamp_u8(temp_c, MIN_TEMP_C, MAX_TEMP_C);
  } else {
    st.target_temp_c = 0;
  }
  return true;
}

// Punto de entrada: detecta automáticamente el formato de la notificación.
inline bool parse_frame(const std::vector<uint8_t> &raw, Status &st) {
  st = Status{};
  if (raw.empty()) return false;
  if (raw.size() == 48) {
    return parse_extended(raw, st);
  }
  if (raw.size() >= 18 && raw.size() <= 20) {
    if (raw[0] == 0xAA && raw[1] == 0x55) return parse_legacy(raw, false, st);
    if (raw[0] == 0xAA && raw[1] == 0x66) return parse_legacy(raw, true, st);
  }
  return false;
}

// --- Textos para la interfaz ----------------------------------------------------
inline const char *protocol_name(Protocol p) {
  switch (p) {
    case Protocol::AA55: return "AA55 clásico";
    case Protocol::AA66: return "AA66 clásico";
    case Protocol::AA55_XOR: return "AA55 cifrado XOR";
    case Protocol::AA66_XOR: return "AA66 cifrado XOR";
    case Protocol::AA55_48: return "AA55 48 bytes";
    case Protocol::AA66_48: return "AA66 48 bytes";
    default: return "Detectando…";
  }
}

inline const char *run_step_text(bool power, uint8_t step) {
  switch (step) {
    case 0: return power ? "En espera" : "Apagado";
    case 1: return "Autotest";
    case 2: return "Ignición";
    case 3: return "Calentando";
    case 4: return "Enfriando";
    case 5: return "Standby";
    case 6: return "Ventilación";
    default: return "Desconocido";
  }
}

inline const char *mode_option_text(uint8_t mode) {
  // Devuelve la opción del selector (Nivel / Termostato) o nullptr si no aplica.
  if (mode == MODE_LEVEL || mode == MODE_MANUAL) return "Nivel";
  if (mode == MODE_THERMO) return "Termostato";
  return nullptr;
}

inline const char *error_text(const Status &st) {
  if (st.error_code == 0) return "Sin errores";

  switch (st.error_family) {
    case ErrorFamily::AA55:
      switch (st.error_code) {
        case 1: return "Fallo de arranque";
        case 2: return "Falta de combustible";
        case 3: return "Voltaje de alimentación fuera de rango";
        case 4: return "Fallo del sensor de salida";
        case 5: return "Fallo del sensor de entrada";
        case 6: return "Fallo de la bomba de impulsos";
        case 7: return "Fallo del ventilador";
        case 8: return "Fallo de la unidad de encendido";
        case 9: return "Sobrecalentamiento";
        case 10: return "Fallo del sensor de sobrecalentamiento";
        case 11: return "Alarma de CO";
        case 50: return "Batería baja";
        default: break;
      }
      break;

    case ErrorFamily::AA66:
      switch (st.error_code) {
        case 1: return "Fallo de voltaje";
        case 2: return "Batería baja";
        case 3: return "Fallo de la unidad de encendido";
        case 4: return "Fallo de la bomba de combustible";
        case 5: return "Sobrecalentamiento";
        case 6: return "Fallo del ventilador";
        case 7: return "Fallo del sensor de aire de admisión";
        case 8: return "Falta de combustible / apagado de llama";
        case 9: return "Fallo del sensor de sobrecalentamiento";
        case 10: return "Fallo en el segundo arranque";
        case 11: return "Advertencia de CO";
        default: break;
      }
      break;

    case ErrorFamily::TWX:
      switch (st.error_code) {
        case 1: return "Fallo de arranque";
        case 2: return "Sin combustible, apagado";
        case 3: return "Anomalía de voltaje";
        case 4: return "Anomalía del sensor de escape";
        case 6: return "Anomalía del sensor de admisión";
        case 7: return "Anomalía de la bomba de aceite";
        case 8: return "Anomalía del ventilador";
        case 9: return "Anomalía de la bujía de encendido";
        case 10: return "Protección de sobrecalentamiento";
        case 11: return "Anomalía del sensor de temperatura del calefactor";
        default: break;
      }
      break;

    default:
      break;
  }
  return "Código de error desconocido";
}

}  // namespace vevor
