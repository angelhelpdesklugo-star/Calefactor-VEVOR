# Calefactor diésel VEVOR por BLE con ESP32-WROOM-32D (ESPHome)

Firmware, configuración y guía completa para controlar un calefactor diésel VEVOR
(app **Caseto** / familia **AirHeaterBLE**) desde un **ESP32-WROOM-32D DevKit de
30 pines** (CH340, USB-C), sin depender obligatoriamente de Home Assistant.

El ESP32 actúa como **puente BLE ↔ WiFi**: se conecta al calefactor como cliente
BLE, publica la telemetría en tiempo real y sirve una interfaz web ligera desde
el propio ESP32. También expone la API nativa de ESPHome (Home Assistant
opcional) y permite MQTT y sensores I2C opcionales.

> **Aviso:** proyecto no oficial, basado en ingeniería inversa pública del
> protocolo AirHeaterBLE/VEVOR. No está afiliado a VEVOR ni a sus apps. Un
> calefactor diésel produce CO y trabaja con combustible: prueba siempre en un
> lugar ventilado, sin dejar el equipo desatendido y conservando sus protecciones
> y sensores originales. El uso es bajo tu responsabilidad.

---

## 1. Arquitectura y alcance

```text
┌──────────────────────────┐        BLE (GATT FFE0/FFE1)       ┌───────────────────────────┐
│ Calefactor diésel VEVOR  │ ◄───────────────────────────────► │ ESP32-WROOM-32D (ESPHome) │
│ AirHeaterBLE             │   notificaciones + comandos       │  - cliente BLE            │
│ app Caseto               │   (solo 1 conexión BLE a la vez)  │  - intérprete AA55/AA66   │
└──────────────────────────┘                                   │  - web UI local (HTTP)    │
                                                               │  - API / OTA cifradas     │
                                                               │  - MQTT opcional          │
                                                               └─────────────┬─────────────┘
                                                                             │ WiFi 2,4 GHz
                                                         ┌───────────────────┼───────────────────┐
                                                         ▼                   ▼                   ▼
                                                  Navegador / móvil    Home Assistant       Broker MQTT
                                                  (LAN o VPN)          (API nativa)         (opcional)
```

### Qué hace

- **Telemetría en tiempo real** (sondeo cada 10 s): estado de marcha, temperatura
  ambiente, temperatura del cuerpo/carcasa, voltaje de alimentación, altitud,
  nivel actual, nivel o temperatura objetivo, código y descripción de error.
- **Controles**: encendido/apagado, modo **Nivel / Termostato**, nivel **1–10**,
  temperatura objetivo **8–36 °C** y botón opcional para sincronizar la hora del
  calefactor (solo protocolos de 48 bytes).
- **Detección automática de protocolo**: AA55 clásico, AA66 clásico, AA55/AA66
  cifrado XOR de 48 bytes y tramas de 48 bytes sin cifrar.
- **Reconexión automática** de WiFi y BLE, portal cautivo si falla el WiFi,
  manejo no bloqueante de errores y sin dependencia de la nube.
- **Dos unidades**: `vevor-heater-1.yaml` y `vevor-heater-2.yaml`, cada una con su
  nombre, su PIN y su clave de API/OTA.

### Lo que debes saber antes de empezar

- **Una sola conexión BLE simultánea.** Mientras el ESP32 esté conectado, la app
  Caseto/AirHeaterBLE del móvil no podrá conectarse (y viceversa). Antes de
  encender el ESP32, **fuerza el cierre de la app** o desactiva el Bluetooth del
  móvil; para usar la app, desconecta/alimenta el ESP32.
- **WiFi de 2,4 GHz solamente.** El ESP32-WROOM-32D no ve redes de 5 GHz.
- **Alcance BLE**: coloca el ESP32 cerca del calefactor (misma estancia; 5–10 m
  sin obstáculos gruesos). El móvil ya no necesita estar cerca.
- **No expongas el ESP32 a Internet.** El acceso remoto va por VPN (Paso 8).

---

## 2. Stack recomendado y justificación

**Recomendación: ESPHome 2026.12.2 con `web_server:` versión 3 y framework
ESP-IDF** (el YAML ya viene así configurado).

| Criterio | ESPHome + `web_server` v3 (elegido) | PlatformIO/Arduino independiente |
|---|---|---|
| Esfuerzo de integración | Bajo: YAML declarativo; BLE, WiFi, OTA, API, MQTT y portal cautivo ya existen y están mantenidos | Alto: habría que programar y mantener gestor WiFi, portal cautivo, servidor web, OTA, reconexión BLE, MQTT, API y autenticación |
| Protocolo del calefactor | Lógica propia aislada en `vevor_heater.h` (C++ estándar) incluida con `includes:` | Misma lógica, pero además hay que envolver todo lo demás |
| Interfaz local sin Home Assistant | `web_server` v3 incrustada en el firmware (`local: true`), con autenticación digest | Habría que diseñar y servir HTML/JS/CSS propios |
| Home Assistant / MQTT | API nativa cifrada y MQTT listos para usar; paquetes opcionales | Desarrollo adicional |
| Comunidad y experiencia | Múltiples YAML de VEVOR BLE funcionando con este mismo esquema (`spin877`, `espnomad`, etc.) | Menos ejemplos listos para este calefactor |
| Mantenimiento y seguridad | Actualizaciones de ESPHome, OTA cifrada, claves y secretos separados | Toda la superficie de seguridad es responsabilidad propia |
| Cuándo elegirlo | Casos normales como este, con o sin Home Assistant, y dos unidades | Solo si se necesita una UI muy específica, control total del loop o hardware muy limitado |

**Puntos clave de la decisión:**

- El componente `ble_client` de ESPHome reconecta solo y permite escribir
  comandos y escuchar notificaciones sin bloquear el bucle principal.
- `web_server` v3 da una UI utilizable desde el navegador; `local: true`
  **incrusta los recursos en el firmware** para que funcione sin Internet (no es
  una restricción de red; la protección es la autenticación digest y la VPN).
- Home Assistant es opcional: la API nativa va cifrada y con `reboot_timeout: 0s`
  el ESP32 no se reinicia si no hay ningún cliente de HA conectado.
- El framework **ESP-IDF** es el recomendado actualmente por ESPHome; el firmware
  se compiló, flasheó y validó contra un calefactor real (variante **AA66 cifrado
  XOR**) con ESP-IDF 6.1.1 y ESPHome 2026.12.2: telemetría continua, detección de
  protocolo y sincronización de controles confirmadas. Si algún día tienes
  problemas con tu toolchain local, cambiar a `type: arduino` es una alternativa
  (las YAML de la comunidad suelen usar Arduino), pero no es necesaria aquí.

---

## 3. Archivos del proyecto

| Archivo | Para qué sirve |
|---|---|
| `vevor-heater-1.yaml` | Configuración completa de la **unidad 1** |
| `vevor-heater-2.yaml` | Configuración completa de la **unidad 2** (misma lógica, otro nombre/MAC/clave) |
| `vevor_heater.h` | Cabecera C++ con el parser multi-protocolo AA55/AA66 y el constructor de comandos |
| `secrets.yaml` | **Tus** secretos (WiFi, MACs, contraseñas, claves). Ya trae claves aleatorias generadas; **edítalo**. No lo compartas ni lo subas a Git |
| `secrets.example.yaml` | Plantilla de `secrets.yaml` sin valores reales |
| `requirements.txt` | Versión de ESPHome fijada y probada (`2026.12.2`) |
| `install.ps1` | Crea `.venv` e instala ESPHome |
| `flash.ps1` | Compila, flashea (USB u OTA) y muestra logs; fija una ruta corta de ESP-IDF en Windows |
| `optional/sht31.yaml` | Paquete opcional: sensor SHT31 (temperatura/humedad I2C) |
| `optional/bme280.yaml` | Paquete opcional: sensor BME280 (temperatura/humedad/presión I2C) |
| `optional/mqtt.yaml` | Paquete opcional: publicación MQTT con descubrimiento para Home Assistant |
| `tests/host_test.cpp` | Pruebas de host de la cabecera C++ (275 comprobaciones) |
| `.gitignore` | Evita subir `.venv`, `.esphome`, `secrets.yaml`, logs, etc. |

---

## 4. Requisitos

**Hardware**

- 2 × ESP32-WROOM-32D DevKit de 30 pines (CH340, USB-C) y 2 cables USB-C **de
  datos** (no solo de carga). Para la primera grabación de cada placa.
- Calefactor VEVOR con alimentación (12 V/24 V) y su mando/display operativo.
- Alimentación USB de 5 V estable para el ESP32 (cargador de pared o convertidor
  12 V/24 V → USB 5 V de calidad si va en vehículo). El ESP32 se comunica por
  BLE: no necesita cables de señal al calefactor.
- Opcional: SHT31 o BME280, cables dupont, y fuente de 3,3 V desde el propio
  ESP32 (Paso 7).
- Un móvil con **nRF Connect** (Nordic Semiconductor) para el paso 2, o un PC con
  Bluetooth LE. En iOS nRF Connect no muestra la MAC; allí se usa el log del
  ESP32 o un Android.

**Software (Windows 10/11)**

- Python 3.10 o superior (probado con 3.14.0) y PowerShell.
- Conexión a Internet la primera vez (descarga de ESPHome y de la cadena de
  compilación ESP-IDF; reserva varios GB libres).
- Driver **WCH CH341SER** si Windows no reconoce el puerto COM de la placa CH340.

---

## 5. Guía paso a paso

### Paso 1 — Instalar ESPHome

Abre PowerShell en la carpeta del proyecto (`C:\Users\Gelote\ESP32`) y ejecuta:

```powershell
powershell -ExecutionPolicy Bypass -File .\install.ps1
```

El script crea el entorno virtual `.venv`, instala `requirements.txt` y muestra
la versión. Debes ver `Version: 2026.12.2`. Si prefieres hacerlo a mano:

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
.\.venv\Scripts\esphome.exe version
```

> **Rutas largas en Windows:** ESP-IDF genera rutas muy profundas. Por eso
> `flash.ps1` usa por defecto `ESPHOME_ESP_IDF_PREFIX=C:\ESPHome\idf` (ruta
> corta). La primera compilación descarga ESP-IDF 6.1.1 y el toolchain ahí
> (puede tardar varios minutos). Si `C:\` no se puede escribir en tu equipo,
> define otra ruta corta antes de ejecutar:
> `$env:ESPHOME_ESP_IDF_PREFIX = 'D:\ESPHome\idf'`.

### Paso 2 — Obtener la MAC BLE, UUIDs y PIN del calefactor

La familia VEVOR/AirHeaterBLE usa normalmente:

| Dato | Valor esperado |
|---|---|
| Nombre anunciado | `BYD-<MAC sin dos puntos><4 dígitos>` (p. ej. `BYD-AABBCC112233`) en muchos mandos; en otros `AirHeaterBLE` o sin nombre |
| Servicio GATT | `0000ffe0-0000-1000-8000-00805f9b34fb` |
| Característica | `0000ffe1-0000-1000-8000-00805f9b34fb` (Write + Notify) |
| PIN por defecto | `1234` (sin *pairing* BLE; el PIN va dentro de los comandos) |

**Con nRF Connect (Android suele ser lo más cómodo):**

1. **Fuerza el cierre de Caseto / AirHeaterBLE** en el móvil (Ajustes → Apps →
   Forzar detención). Si puedes, apaga el Bluetooth de los otros móviles que
   hayan usado la app. Solo se admite una conexión BLE a la vez.
2. Enciende el calefactor y colócalo cerca del móvil.
   En muchos mandos VEVOR puedes consultar el nombre Bluetooth local pulsando
   **Encendido + M durante 3 s**: la pantalla muestra 4 caracteres hexadecimales
   (`0-F`), que son el sufijo del nombre anunciado. Si muestra `NULL`, el mando
   no tiene módulo Bluetooth o está desconectado.
3. Abre nRF Connect → **Scan**. Busca **`BYD-`** (el prefijo `BYD-` es el nombre
   del módulo del calefactor, no un coche) o `AirHeaterBLE`. En el formato
   `BYD-AABBCC112233`, la MAC es `AA:BB:CC:11:22:33` (los 12 caracteres tras
   `BYD-`); los 4 últimos dígitos (`2233`) coinciden con los que muestra el
   mando. Comprueba que el dispositivo tiene el servicio `FFE0`. Si hay varios,
   el del calefactor será el que aparezca/desaparezca al apagarlo y encenderlo.
4. Conéctate a él → pestaña **Client**. Comprueba que existen el servicio
   `FFE0` y la característica `FFE1`. Si tu unidad muestra otros UUIDs, anótalos
   para ponerlos en las sustituciones `service_uuid` / `characteristic_uuid`.
5. Activa **Notify** en `FFE1` (icono de flechas) y escribe en Hex/Uint8 array:

   ```text
   AA 55 0C 22 01 00 00 2F
   ```

   (Es el comando de estado con PIN 1234; si tu PIN es otro, calcula los bytes
   con la fórmula de la sección 6.2). Si la característica admite escritura con y
   sin respuesta, prueba primero la escritura normal y, si no responde, la
   escritura sin respuesta.
6. Deberías recibir una notificación de **18–20 bytes** que empieza por `AA 55`
   o `AA 66`, o de **48 bytes** que empieza por `AA 55`/`AA 66` (sin cifrar) o
   por `DA 34`/`DA 07` (cifrada XOR; el firmware la descifra automáticamente).
   Anota la longitud y los primeros bytes: te servirán para saber qué variante
   tienes.
7. Desconecta nRF Connect y cierra la app. Si el calefactor se queda "pillado"
   con la conexión del móvil, apágalo y enciéndelo de nuevo.

**PIN:** si alguna vez lo cambiaste en Caseto, pon el nuevo valor en
`heater_pin` (sustitución del YAML, por defecto `"1234"`), **sin ceros a la
izquierda** (escribe `123`, no `0123`). No es una contraseña de emparejamiento
BLE; son los bytes 2 y 3 de cada comando.

**Si usas iOS o no ves la MAC:** iOS oculta la MAC a las apps. Alternativas:

- Usa un Android o un PC con nRF Connect for Desktop y un adaptador BLE.
- Usa el propio ESP32: el firmware registra en el log cada 5 s los anuncios BLE
  de dispositivos con nombre parecido a calefactor (`BYD-…`, `AirHeater…`,
  `Heater…`, `VEVOR…`):
  `Anuncio BLE: nombre="BYD-AABBCC112233" MAC=AA:BB:CC:11:22:33 RSSI=-62 dBm`.
  Con `secrets.yaml` aún sin MAC correcta, ejecuta
  `.\flash.ps1 vevor-heater-1.yaml -Port COM3` (o `esphome logs`) y mira los
  logs serie; allí verás la MAC. Después ponla en `secrets.yaml` y actualiza.

**Comprobación de UUIDs distintos:** si en nRF Connect ves la característica
pero el firmware no recibe tramas, revisa en los logs
`Notificación no reconocida` o que no llega nada. Ajusta `service_uuid` y
`characteristic_uuid` en las sustituciones del YAML y vuelve a flashear.

### Paso 3 — Configurar `secrets.yaml` y revisar los YAML

Edita `secrets.yaml` (está en `.gitignore`; no lo compartas):

```yaml
wifi_ssid: "TU_RED_24GHZ"
wifi_password: "TU_CLAVE_WIFI"
ap_password: "..."            # mínimo 8 caracteres, red de emergencia
web_password: "..."           # contraseña de la UI web (usuario: admin)
heater_mac_1: "AA:BB:CC:DD:EE:FF"   # MAC real de la unidad 1
heater_mac_2: "AA:BB:CC:DD:EE:00"   # MAC real de la unidad 2
api_encryption_key_1: "..."   # clave API/OTA de la unidad 1
api_encryption_key_2: "..."   # clave API/OTA de la unidad 2
# mqtt_broker / mqtt_username / mqtt_password: solo si usas optional/mqtt.yaml
```

- Deja `wifi_ssid`/`wifi_password` de una red **2,4 GHz**. Si tu router usa el
  mismo nombre en 2,4 y 5 GHz, normalmente funciona; si no, usa el SSID de 2,4.
- Las claves `api_encryption_key_1/2`, `ap_password` y `web_password` ya vienen
  generadas al azar y son distintas de las de los ejemplos de la comunidad.
  Puedes regenerarlas antes de producción:

  ```powershell
  python -c "import secrets,base64;print(base64.b64encode(secrets.token_bytes(32)).decode())"
  python -c "import secrets;print(secrets.token_urlsafe(12))"
  ```

  Si cambias la clave de API de una unidad ya flasheada, tendrás que
  actualizarla por USB una vez (la OTA cifrada usa esa misma clave).
- En `vevor-heater-1.yaml` revisa las sustituciones de cabecera:
  `name`, `friendly_name`, `timezone` (por defecto `Europe/Madrid`),
  `heater_pin`, `ap_ssid`, `service_uuid`, `characteristic_uuid`.
  `vevor-heater-2.yaml` ya tiene `vevor-heater-2`, `Calefactor VEVOR 2`,
  `Vevor-Heater-2` y usa `heater_mac_2` / `api_encryption_key_2`.
- Valida la configuración (no necesita hardware):

  ```powershell
  .\.venv\Scripts\esphome.exe config vevor-heater-1.yaml
  .\.venv\Scripts\esphome.exe config vevor-heater-2.yaml
  ```

  Debe terminar con `Configuration is valid!` y código de salida 0.

### Paso 4 — Driver CH340 y primera grabación por USB

1. Conecta la placa ESP32 al PC con un cable USB-C de datos. En el Administrador
   de dispositivos de Windows, dentro de **Puertos (COM y LPT)**, debe aparecer
   algo como `USB-SERIAL CH340 (COM3)`. Anota el COM.
2. Si aparece como dispositivo desconocido o no aparece:
   - instala el driver oficial **WCH CH341SER** (web de WCH: `CH341SER.EXE`);
   - prueba otro cable USB-C de datos y otro puerto USB;
   - vuelve a enchufar y comprueba el COM en el Administrador de dispositivos.
3. Compila y flashea la **unidad 1** (sustituye `COM3` por tu puerto):

   ```powershell
   powershell -ExecutionPolicy Bypass -File .\flash.ps1 vevor-heater-1.yaml -Port COM3
   ```

   `flash.ps1` fija `ESPHOME_ESP_IDF_PREFIX=C:\ESPHome\idf` si no lo tienes
   definido, ejecuta `esphome run` con compilación, sube el firmware y abre los
   logs. La primera vez descarga ESP-IDF 6.1.1 y el toolchain (varios minutos,
   necesita Internet); las siguientes compilaciones son incrementales y rápidas.
4. Si la placa no entra sola en modo de grabación (error tipo
   `Failed to connect to ESP32` / `Timed out waiting for packet header`):
   mantén pulsado **BOOT**, pulsa y suelta **EN** (reset), suelta **BOOT** y
   vuelve a lanzar el comando. También puedes probar a velocidad menor:

   ```powershell
   $env:ESPHOME_ESP_IDF_PREFIX = 'C:\ESPHome\idf'
   .\.venv\Scripts\esphome.exe run vevor-heater-1.yaml --device COM3 --upload_speed 115200
   ```

5. Cuando aparezca `WiFi: ... IP: 192.168.x.x` y los logs del calefactor, pulsa
   `Ctrl+C` para salir de los logs (o déjalos abiertos para depurar).
6. **Unidad 2**: conecta la segunda placa y ejecuta

   ```powershell
   powershell -ExecutionPolicy Bypass -File .\flash.ps1 vevor-heater-2.yaml -Port COM5
   ```

   No flashes el mismo YAML en las dos placas: cada una tiene nombre, MAC y clave
   propios.

7. **Actualizaciones por WiFi (OTA)**, una vez flasheada por USB y conectada a la
   misma red:

   ```powershell
   powershell -ExecutionPolicy Bypass -File .\flash.ps1 vevor-heater-1.yaml -Ota
   ```

   La OTA va cifrada con la misma clave que la API nativa de esa unidad (el
   `ota:` del YAML hereda `api_encryption_key_1` o `_2`). La subida HTTP sin
   cifrar de `web_server` está desactivada (`ota: false`); solo el portal
   cautivo (AP de emergencia, cuando falla el WiFi) conserva `/update` como
   vía de recuperación.

**Comandos manuales equivalentes** (si no usas `flash.ps1`):

```powershell
$env:ESPHOME_ESP_IDF_PREFIX = 'C:\ESPHome\idf'
.\.venv\Scripts\esphome.exe run vevor-heater-1.yaml --device COM3
.\.venv\Scripts\esphome.exe run vevor-heater-1.yaml --device OTA
.\.venv\Scripts\esphome.exe logs vevor-heater-1.yaml --device COM3
```

### Paso 5 — Primer arranque, WiFi y UI web local

1. Al arrancar, el ESP32 se conecta al WiFi configurado (2,4 GHz) y luego busca
   el calefactor por BLE. La primera encuesta se envía automáticamente 750 ms
   después de conectar; después se repite cada 10 s.
2. **Si no encuentra el WiFi**, crea un punto de acceso de emergencia con SSID
   `Vevor-Heater-1` (unidad 2: `Vevor-Heater-2`) y la contraseña `ap_password`
   de `secrets.yaml`. Conéctate desde el móvil/PC; debería abrirse el portal
   cautivo. Si no se abre, navega a `http://192.168.4.1`. Desde ahí puedes
   introducir otras credenciales WiFi. (El AP es solo una red de rescate local;
   no tiene salida a Internet.)
3. **Averigua la IP** del ESP32: en los logs serie (`WiFi: ... IP: ...`), en la
   lista de clientes DHCP del router, o mediante mDNS:
   - `http://vevor-heater-1.local` (unidad 2: `http://vevor-heater-2.local`).
     En Windows, la resolución `.local` necesita mDNS/Bonjour; si no funciona,
     usa la IP directamente.
4. Abre la UI en el navegador. Te pedirá autenticación **digest**:
   usuario `admin`, contraseña `web_password`. Verás:
   - **Controles**: `Encendido`, `Modo` (Nivel / Termostato), `Nivel` (1–10),
     `Temperatura objetivo` (8–36 °C), `Sincronizar hora`, `Consultar estado ahora`.
   - **Telemetría**: `Estado de marcha`, `Temperatura ambiente`,
     `Temperatura del cuerpo`, `Voltaje`, `Altitud`, `Nivel actual`,
     `Código de error`, `Descripción del error`.
   - **Diagnóstico**: `Calefactor encendido`, `BLE conectado`,
     `Telemetría al día`, `Estado BLE`, `Protocolo detectado`,
     `Última trama recibida`, `Señal WiFi`, `Tiempo encendido`, `Dirección IP`,
     `Versión ESPHome`.
5. Comprueba primero que `BLE conectado` = ON, `Telemetría al día` = ON y que
   `Protocolo detectado` muestra una de las variantes (`AA55 clásico`,
   `AA66 clásico`, `AA55 cifrado XOR`, `AA66 cifrado XOR`, `AA55 48 bytes`,
   `AA66 48 bytes`). Si se queda en `Detectando…` o `BLE conectado` = OFF, ve a
   la sección 8 (Solución de problemas).

**Home Assistant (opcional, no necesario para la UI local):** añade la
integración **ESPHome** con la IP o `vevor-heater-1.local`, puerto `6053` y la
clave `api_encryption_key_1` (unidad 2: `api_encryption_key_2`). Las entidades
aparecen automáticamente. Con `api: reboot_timeout: 0s` el ESP32 no se reinicia
aunque no haya ningún cliente de HA conectado.

> **Interfaz móvil (`web/app.js`):** la página es propia, en español, con botones
> grandes y una lista de actividad. Sustituye a la interfaz estándar de
> `web_server` v3 y no necesita Internet. La actividad se guarda en cada móvil y
> solo recoge lo ocurrido con la página abierta. El registro técnico se consulta
> con `esphome logs`.

### Paso 6 — Probar telemetría y comandos

Hazlo primero en banco o en lugar ventilado y con el calefactor alimentado
correctamente. Ten abiertos los logs (`flash.ps1` sin `-NoLogs`, o
`esphome logs ... --device COM3`) y la UI web.

**Telemetría**

- Compara `Temperatura ambiente`, `Temperatura del cuerpo`, `Voltaje`, `Altitud`
  y `Estado de marcha` con el display del calefactor o la app Caseto (cuando el
  ESP32 no esté conectado).
- Pulsa `Consultar estado ahora`: debe actualizarse `Última trama recibida` (hex)
  y la telemetría. El sondeo automático es cada 10 s; `Telemetría al día` pasa a
  OFF si pasan más de 30 s sin una trama válida.
- `Protocolo detectado` debe coincidir con lo observado en nRF Connect (por
  ejemplo, 48 bytes cifrados que empiezan por `DA 34` → `AA55 cifrado XOR`).
- En logs, nivel `INFO`, verás `Protocolo detectado: ...` y avisos si llega una
  notificación no reconocida (con su hex). Para depurar más, cambia
  `logger: level: DEBUG` en el YAML y reflashea.

**Comandos**

1. **Encendido**: activa `Encendido`. El estado debe pasar por `Autotest` →
   `Ignición` → `Calentando` (la ignición diésel tarda unos minutos; es normal).
   `Calefactor encendido` se pone ON.
2. **Apagado**: desactívalo. El calefactor entra en `Enfriando` y tarda varios
   minutos en apagarse del todo; es normal. El estado `Apagado`/`En espera`
   depende de la telemetría.
3. **Modo Termostato**: selecciona `Modo` → `Termostato`, pon
   `Temperatura objetivo` en 22 °C. Al fijar la temperatura, si la telemetría aún
   indica otro modo, el firmware envía primero el comando de modo, espera 700 ms
   y envía la temperatura. Prueba luego 24 °C.
4. **Modo Nivel**: selecciona `Modo` → `Nivel` y pon `Nivel` en 4 (luego 6). El
   firmware envía primero el cambio de modo si la telemetría indica otro modo.
5. **Errores**: con el calefactor sano, `Código de error` = 0 y
   `Descripción del error` = `Sin errores`. Si el calefactor reporta un fallo,
   se muestra el código y la descripción traducida (sección 6.4).
6. **Sincronizar hora** (solo protocolos de 48 bytes): pulsa el botón cuando SNTP
   ya tenga hora (unos segundos tras conectar WiFi). En protocolos clásicos el
   botón no envía nada y deja un aviso en el log.

> **Importante:** si un ajuste no llega al calefactor, comprueba en este orden:
> (1) `BLE conectado` = ON, (2) PIN correcto, (3) que la app del móvil no esté
> conectada, (4) logs serie y `Última trama recibida`, (5) prueba el mismo
> comando en bruto con nRF Connect (sección 6.2) para separar problemas de
> firmware de problemas del calefactor.

### Paso 7 — Opcionales: sensores I2C, MQTT y alertas

#### 7.1 SHT31 o BME280 por I2C

Conexiones (ESP32-WROOM-32D DevKit de 30 pines):

| Sensor | Sensor | ESP32 |
|---|---|---|
| SHT31 / BME280 | VIN / VCC | **3V3** (no 5 V) |
| SHT31 / BME280 | GND | **GND** |
| SHT31 / BME280 | SDA | **GPIO21** |
| SHT31 / BME280 | SCL | **GPIO22** |

- SHT31: dirección I2C `0x44` (la mayoría de módulos).
- BME280: dirección `0x76` por defecto; si tu módulo usa `0x77`, cambia
  `address:` en `optional/bme280.yaml`.
- Añade al **principio** de `vevor-heater-1.yaml` (y de `vevor-heater-2.yaml` si
  corresponde), justo después del bloque `substitutions:` o antes de `esphome:`,
  un bloque `packages:` a nivel raíz:

  ```yaml
  packages:
    sht31: !include optional/sht31.yaml
  ```

  o, para BME280:

  ```yaml
  packages:
    bme280: !include optional/bme280.yaml
  ```

- **Incluye solo uno de los dos** (SHT31 o BME280) por configuración: ambos
  paquetes declaran el bloque `i2c:` con el mismo `id`. Si quieres los dos a la
  vez, tendrás que unificar el bus `i2c:` y los sensores manualmente.
- Coloca el sensor lejos del escape y de la carcasa caliente para medir
  temperatura ambiente real.
- Vuelve a validar y flashear. Aparecerán `Temperatura ambiente (SHT31)`,
  `Humedad ambiente (SHT31)` (y `Presión atmosférica (BME280)` si usas BME280).

#### 7.2 MQTT

1. Rellena `mqtt_broker`, `mqtt_username` y `mqtt_password` en `secrets.yaml`.
   Si tu broker no usa autenticación, borra `username`/`password` en
   `optional/mqtt.yaml`.
2. Añade el paquete (puedes combinarlo con el sensor):

   ```yaml
   packages:
     sht31: !include optional/sht31.yaml
     mqtt: !include optional/mqtt.yaml
   ```

3. Valida, flashea y comprueba en el broker:
   - Disponibilidad: `<name>/status` → `online` / `offline` (birth/will).
   - Estado y sensores: `<name>/...` (por ejemplo `<name>/sensor/...`); el tema
     exacto de cada entidad se puede ver en el log de ESPHome o en MQTT Explorer.
   - Descubrimiento para Home Assistant: prefijo `homeassistant`, con
     `discovery: true`. Si ya usas la API nativa con HA, puedes elegir una de
     las dos integraciones para no duplicar entidades.

#### 7.3 Alertas (voltaje bajo, temperatura mínima, errores)

Las alertas no van dentro del firmware para no añadir dependencias ni claves de
terceros; se configuran en Home Assistant (o en Node-RED/MQTT) usando las
entidades del ESP32. Sustituye los `entity_id` por los reales de tu HA
(Ajustes → Dispositivos y servicios → Entidades) y el servicio de notificación
(`notify.mobile_app_...`, Telegram, etc.).

Ejemplo de automatización en HA (voltaje bajo en un sistema de 12 V; ajusta el
umbral a 12,0 V o al que corresponda a tu batería; en 24 V usa ~24 V):

```yaml
alias: VEVOR 1 - voltaje bajo
triggers:
  - trigger: numeric_state
    entity_id: sensor.calefactor_vevor_1_voltaje
    below: 12.0
    for:
      minutes: 1
actions:
  - action: notify.mobile_app_mi_movil
    data:
      title: "Calefactor VEVOR 1"
      message: >-
        Voltaje bajo: {{ states('sensor.calefactor_vevor_1_voltaje') }} V
mode: single
```

Temperatura ambiente mínima (usa el sensor del calefactor o el SHT31/BME280):

```yaml
alias: VEVOR 1 - temperatura ambiente baja
triggers:
  - trigger: numeric_state
    entity_id: sensor.calefactor_vevor_1_temperatura_ambiente
    below: 5
    for:
      minutes: 2
actions:
  - action: notify.mobile_app_mi_movil
    data:
      title: "Calefactor VEVOR 1"
      message: >-
        Temperatura ambiente {{ states('sensor.calefactor_vevor_1_temperatura_ambiente') }} °C
mode: single
```

Fallo del calefactor (código de error distinto de 0):

```yaml
alias: VEVOR 1 - error del calefactor
triggers:
  - trigger: numeric_state
    entity_id: sensor.calefactor_vevor_1_codigo_de_error
    above: 0
actions:
  - action: notify.mobile_app_mi_movil
    data:
      title: "Calefactor VEVOR 1"
      message: >-
        Error {{ states('sensor.calefactor_vevor_1_codigo_de_error') }}:
        {{ states('sensor.calefactor_vevor_1_descripcion_del_error') }}
mode: single
```

Para **Telegram** desde HA: configura la integración `telegram_bot` (token del
bot y `chat_id` en tus secretos de HA) y usa
`action: telegram_bot.send_message` con `target: !secret telegram_chat_id` y
`message: ...`. Para **Node-RED/MQTT**: suscríbete a los temas de estado del
ESP32 y usa un nodo `switch`/`change` + notificación; los temas exactos los ves
en MQTT Explorer o en los logs de ESPHome. También puedes usar webhooks de HA.

### Paso 8 — Acceso remoto seguro (VPN) y buenas prácticas

- **Nunca reenvíes puertos** del router (80, 6053, 323, 1883, etc.) al ESP32. La
  UI web es HTTP (la autenticación digest no cifra el contenido) y el ESP32 no
  está pensado para exponerse a Internet.
- **Usa una VPN** para acceder desde fuera de casa:
  - **WireGuard** en el router, en un Raspberry Pi o como add-on de Home
    Assistant; configura el móvil/PC como cliente VPN.
  - **Tailscale** o **ZeroTier** en el móvil/PC y en un dispositivo de la LAN
    (por ejemplo, un *subnet router* de Tailscale que anuncie tu red local).
  - Conectado a la VPN, abre `http://<IP-del-ESP32>` o
    `http://vevor-heater-1.local` como si estuvieras en casa. El ESP32 no
    ejecuta VPN por sí mismo.
- **Protege la LAN**: idealmente separa IoT en una VLAN/SSID propio, limita el
  acceso a administración y mantén el router actualizado.
- **Secretos**: no compartas `secrets.yaml`; no reutilices claves de ejemplos
  públicos; usa claves API/OTA distintas por unidad (ya configurado); rota
  `web_password`, `ap_password` y `api_encryption_key_N` si sospechas que se han
  filtrado. Si cambias la clave de API de un ESP32 ya flasheado, actualízalo una
  vez por USB.
- **Actualizaciones**: usa `flash.ps1 ... -Ota` (OTA cifrada). La UI web no
  permite subir firmware por HTTP (`ota: false`), salvo la vía de recuperación
  del portal cautivo cuando el AP de emergencia está activo (protegido con
  `ap_password`); mantén esa contraseña fuerte.
- **Portal cautivo**: el AP de emergencia solo se activa si falla el WiFi, usa
  WPA2 con `ap_password`; cámbialo por uno largo y no lo dejes como red abierta.
- **BLE**: el enlace con el calefactor no está cifrado de forma fuerte (XOR con
  clave fija `password` en las variantes de 48 bytes) y los comandos llevan el
  PIN en claro. Mantén el ESP32 y el calefactor en un entorno físico de
  confianza; no es un protocolo para redes hostiles.
- **Seguridad del calefactor**: esta interfaz no sustituye las protecciones del
  calefactor. No confíes solo en la web para límites de temperatura, CO o
  combustible; el calefactor debe tener sus sensores y alarmas operativos.

---

## 6. Referencia del protocolo

Resumen práctico de lo implementado en `vevor_heater.h`. Fuentes al final.

### 6.1 Transporte BLE

| Elemento | Valor |
|---|---|
| Servicio | `0000ffe0-0000-1000-8000-00805f9b34fb` |
| Característica | `0000ffe1-0000-1000-8000-00805f9b34fb` (Write + Notify) |
| Nombre típico | `BYD-<MAC sin dos puntos><4 dígitos>` (p. ej. `BYD-AABBCC112233`) o `AirHeaterBLE` |
| Conexiones | Solo una simultánea |
| Cifrado de estado | XOR con la clave ASCII `password` (`70 61 73 73 77 6F 72 64`) repetida, solo en tramas de 48 bytes de las variantes cifradas |
| Cifrado de comandos | **Ninguno**: los comandos siempre son 8 bytes `AA 55` en claro, incluso en calefactores cifrados |

### 6.2 Comandos (8 bytes, siempre en claro)

```text
AA 55 PIN_HI PIN_LO CMD ARG_LO ARG_HI CHECKSUM
```

- `PIN_HI = PIN / 100`, `PIN_LO = PIN % 100` (PIN 1234 → `0x0C`, `0x22`).
- `ARG_LO = ARG & 0xFF`, `ARG_HI = (ARG >> 8) & 0xFF`.
- `CHECKSUM = (PIN_HI + PIN_LO + CMD + ARG_LO + ARG_HI) & 0xFF`.

| Comando | `CMD` | `ARG` | Ejemplo con PIN 1234 |
|---|---|---|---|
| Solicitar estado / ping | `0x01` | `0` | `AA 55 0C 22 01 00 00 2F` |
| Modo Nivel | `0x02` | `1` | `AA 55 0C 22 02 01 00 31` |
| Modo Termostato | `0x02` | `2` | `AA 55 0C 22 02 02 00 32` |
| Encender | `0x03` | `1` | `AA 55 0C 22 03 01 00 32` |
| Apagar | `0x03` | `0` | `AA 55 0C 22 03 00 00 31` |
| Ajustar parámetro | `0x04` | nivel `1..10` o temperatura | ver abajo |
| Sincronizar hora (48 B) | `0x0A` | minutos desde medianoche (`0..1439`) | 12:30 → 750 → `AA 55 0C 22 0A EE 02 28` |

**Ajustar nivel o temperatura (`0x04`):**

- En modo Nivel: `ARG` = nivel `1..10` (lo limita el firmware y también el
  calefactor). Nivel 5 → `AA 55 0C 22 04 05 00 37`.
- En modo Termostato: `ARG` = temperatura objetivo en la unidad que use el
  calefactor:
  - AA55 (clásico/cifrado/48 B) y AA66 clásico: **°C**, `8..36`.
    22 °C → `AA 55 0C 22 04 16 00 48`.
  - AA66 de 48 bytes con byte 27 = 1 (**°F**): la UI sigue mostrando °C y el
    firmware convierte `ARG = round(°C × 9/5 + 32)`. Para 72 °F →
    `AA 55 0C 22 04 48 00 7A`.
- El calefactor suele necesitar que el modo esté fijado antes de aceptar el
  parámetro. Por eso el firmware envía primero `0x02` si el modo real no coincide
  y espera **700 ms** (retardo no bloqueante) antes de `0x04`. El script usa
  `mode: restart`: un ajuste nuevo cancela la espera del anterior.

**Fórmula para otro PIN** (por ejemplo, 5678 → `56 = 0x38`, `78 = 0x4E`):
`AA 55 38 4E 01 00 00 87` (ping). El PIN se configura en la sustitución
`heater_pin` del YAML.

### 6.3 Tramas de estado

#### A) AA55 clásico — 18–20 bytes, header `AA 55`, little-endian

| Byte(s) | Campo |
|---|---|
| 0–1 | Cabecera `AA 55` |
| 3 | Estado de encendido (`0`/`1`) |
| 4 | Código de error AA55 |
| 5 | Paso de marcha (ver 6.5) |
| 6–7 | Altitud, `uint16` LE (metros) |
| 8 | Modo (`1` Nivel, `2` Termostato, `3` Manual) |
| 9 | Nivel objetivo (modo 1) o temperatura objetivo °C (modo 2) |
| 10 | Nivel activo − 1 (modos 2 y 3) |
| 11–12 | Voltaje, `uint16` LE / 10 |
| 13–14 | Temperatura de carcasa, `int16` LE, grados enteros °C |
| 15–16 | Temperatura ambiente, `int16` LE, grados enteros °C |

> Nota: algunas YAML de la comunidad leen el error en el byte 17; eso corresponde
> al diseño AA66. Aquí se usa el byte 4 para `AA 55` y el 17 para `AA 66`,
> seleccionando por la cabecera.

#### B) AA66 clásico — 20 bytes, header `AA 66`, little-endian

Mismos campos que AA55 en los bytes 3, 5, 6–7, 8, 9, 10, 11–12, 13–14 y 15–16,
con estas diferencias:

- Byte 9: nivel (modo 1) o temperatura °C (modo 2), con límites `1..10` y `8..36`.
- Byte 17: error crudo. `error = raw & 0x3F`; los bits 6–7 indican familia
  (`0` = XMZ, usa la tabla AA66; otras → descripción desconocida). No hay byte
  44 en tramas clásicas, así que no se aplica TWX.
- Sin byte de unidad de temperatura: se interpreta en °C.

#### C) Tramas de 48 bytes (clásicas extendidas, sin cifrar o XOR), big-endian

- Cabecera interior `AA 55` o `AA 66` (offset 0–1). En variantes cifradas toda
  la trama va XOR con `password` repetida; al descifrar aparece la cabecera.
  El parser prueba primero la cabecera en claro y, si no, descifra XOR y vuelve a
  comprobar. `DA 34` → `AA 55` cifrado; `DA 07` → `AA 66` cifrado.

| Byte(s) | Campo |
|---|---|
| 2 | Comando de respuesta |
| 3 | Estado de encendido |
| 4 | Error AA55 (solo familia AA55) |
| 5 | Paso de marcha |
| 6–7 | Altitud `uint16` BE / 10 |
| 8 | Modo |
| 9 | Objetivo crudo (temperatura °C, o °F en AA66 si byte 27 = 1) |
| 10 | Nivel `1..10` (en todas las variantes de 48 bytes) |
| 11–12 | Voltaje `uint16` BE / 10 |
| 13–14 | Temperatura de carcasa `int16` BE, °C enteros (sin /10) |
| 17 | Marcador de cuatro niveles (`0xF0` en placas compatibles) |
| 19–20 | Hora del dispositivo, minutos desde medianoche, BE |
| 21–25 | Temporizador: inicio (BE), duración (BE), habilitado |
| 26 | Idioma |
| 27 | Unidad de temperatura (solo AA66): `0` = °C, `1` = °F |
| 29 | Bomba / RF433 (`20` off, `21` on) |
| 31 | Auto start/stop |
| 32–33 | Temperatura ambiente `int16` BE / 10 |
| 34 | Offset de temperatura (`int8`) |
| 35 | Error crudo AA66 (solo familia AA66) |
| 37–39 | Sensor de CO (presencia y ppm BE) |
| 40–43 | Número de pieza `uint32` LE |
| 44 | Versión de placa: `6` = TWX |

- **AA55 de 48 bytes**: error en el byte 4; no usa byte 27 (siempre °C). Si
  `motherboard == 6`, el código del byte 4 se describe con la tabla TWX.
- **AA66 de 48 bytes**: error en el byte 35. Si `motherboard == 6`: código
  completo y tabla TWX. Si no, `error = raw & 0x3F` y familia `raw >> 6`
  (`0` = XMZ → tabla AA66; otra → desconocido). El byte 27 = 1 hace que el
  objetivo del byte 9 esté en °F y se convierta a °C para la UI.
- **Límites de nivel**: algunas placas (por ejemplo, `motherboard == 6` o con
  marcador `0xF0`) limitan el nivel máximo a 5 o 4 en la app original. La UI
  mantiene 1–10 como pediste; si tu placa ignora valores altos, usa 1–4/1–5.
- El firmware actual no expone temporizador, idioma, RF433, offset, CO ni número
  de pieza; se limitan a telemetría/controles descritos. La trama completa se
  puede ver en `Última trama recibida` para diagnóstico.

### 6.4 Tablas de errores

**AA55** (byte 4 en AA55 clásico/48 B; si `motherboard == 6` se usa la tabla TWX):

| Código | Descripción |
|---|---|
| 0 | Sin errores |
| 1 | Fallo de arranque |
| 2 | Falta de combustible |
| 3 | Voltaje de alimentación fuera de rango |
| 4 | Fallo del sensor de salida |
| 5 | Fallo del sensor de entrada |
| 6 | Fallo de la bomba de impulsos |
| 7 | Fallo del ventilador |
| 8 | Fallo de la unidad de encendido |
| 9 | Sobrecalentamiento |
| 10 | Fallo del sensor de sobrecalentamiento |
| 11 | Alarma de CO |
| 50 | Batería baja |

**AA66** (byte 17 clásico o byte 35 de 48 B, solo familia XMZ):

| Código | Descripción |
|---|---|
| 1 | Fallo de voltaje |
| 2 | Batería baja |
| 3 | Fallo de la unidad de encendido |
| 4 | Fallo de la bomba de combustible |
| 5 | Sobrecalentamiento |
| 6 | Fallo del ventilador |
| 7 | Fallo del sensor de aire de admisión |
| 8 | Falta de combustible / apagado de llama |
| 9 | Fallo del sensor de sobrecalentamiento |
| 10 | Fallo en el segundo arranque |
| 11 | Advertencia de CO |

**TWX** (`motherboard == 6`):

| Código | Descripción |
|---|---|
| 1 | Fallo de arranque |
| 2 | Sin combustible, apagado |
| 3 | Anomalía de voltaje |
| 4 | Anomalía del sensor de escape |
| 6 | Anomalía del sensor de admisión |
| 7 | Anomalía de la bomba de aceite |
| 8 | Anomalía del ventilador |
| 9 | Anomalía de la bujía de encendido |
| 10 | Protección de sobrecalentamiento |
| 11 | Anomalía del sensor de temperatura del calefactor |

Códigos no listados o familias no reconocidas → `Código de error desconocido`.
Si el código es 0 → `Sin errores`.

### 6.5 Pasos de marcha y modos

| Paso | Texto en la UI |
|---|---|
| 0 | `Apagado` (si no está encendido) / `En espera` (si está encendido) |
| 1 | `Autotest` |
| 2 | `Ignición` |
| 3 | `Calentando` |
| 4 | `Enfriando` |
| 5 | `Standby` |
| 6 | `Ventilación` |
| otro | `Desconocido` |

Modos: `0` manual/apagado, `1` Nivel, `2` Termostato, `3` manual/ventilación,
`4` Max Heat. La UI solo ofrece Nivel y Termostato; el modo 3 se muestra como
Nivel a efectos del selector, y al ajustar nivel/temperatura el firmware envía
el modo 1 o 2 si la telemetría no coincide.

---

## 7. Pruebas automáticas

La lógica de protocolo se prueba ejecutando la **misma cabecera C++** del
firmware en el PC (sin ESP32). `tests/host_test.cpp` cubre construcción de
comandos, checksums, PIN personalizado, tramas clásicas AA55/AA66, tramas de 48
bytes en claro y XOR, °F/°C, valores negativos, límites, errores y textos.

Con `g++` o `clang++`:

```powershell
g++ -std=c++17 -O1 -Wall -Wextra -I. tests/host_test.cpp -o tests/host_test.exe
.\tests\host_test.exe
```

En este proyecto se usó `ziglang` (instalado solo para pruebas, no está en
`requirements.txt`):

```powershell
.\.venv\Scripts\python.exe -m pip install ziglang
.\.venv\Scripts\python.exe -m ziglang c++ -std=c++17 -O1 -Wall -Wextra -I. tests\host_test.cpp -o tests\host_test.exe
.\tests\host_test.exe
```

Resultado esperado: `OK: 275 comprobaciones superadas.`

Validación de las configuraciones YAML (incluye paquetes opcionales):

```powershell
.\.venv\Scripts\esphome.exe config vevor-heater-1.yaml
.\.venv\Scripts\esphome.exe config vevor-heater-2.yaml
```

Para probar un paquete opcional, añade el bloque `packages:` al YAML y vuelve a
ejecutar `esphome config`; `flash.ps1` compilará el resultado.

---

## 8. Solución de problemas

| Síntoma | Causa probable y solución |
|---|---|
| `esphome.exe` no se reconoce o PowerShell bloquea scripts | Ejecuta con `powershell -ExecutionPolicy Bypass -File .\install.ps1` o `...-File .\flash.ps1 ...`; comprueba que existe `.venv\Scripts\esphome.exe` |
| No aparece ningún COM para la placa | Instala el driver WCH CH341SER, usa un cable USB-C de datos, prueba otro puerto USB; mira "Puertos (COM y LPT)" en el Administrador de dispositivos |
| `Failed to connect to ESP32` / timeout al flashear | Mantén BOOT, pulsa EN, suelta BOOT y reintenta; baja la velocidad con `--upload_speed 115200`; prueba otro cable/puerto |
| Error de compilación con rutas largas (`bits/c++config.h`, `cannot execute 'as'`) | Usa `flash.ps1` (fija `ESPHOME_ESP_IDF_PREFIX=C:\ESPHome\idf`) o define esa variable antes de `esphome run`; si cambiaste de ruta, borra la caché antigua de ESP-IDF y recompila |
| La primera compilación tarda mucho o se corta la descarga | Es normal la primera vez (ESP-IDF + toolchain). Vuelve a ejecutar: la descarga se reanuda desde la caché. Comprueba Internet, proxy/firewall y espacio libre |
| `BLE conectado` = OFF y no conecta | El calefactor debe estar encendido; MAC correcta en `secrets.yaml` (si el anuncio es `BYD-AABBCC112233`, la MAC es `AA:BB:CC:11:22:33`); la app Caseto/AirHeaterBLE debe estar cerrada a la fuerza y otros móviles con Bluetooth cerca apagados; acerca el ESP32; revisa logs (`BLE disconnected`, anuncios `ble_scan` con MAC). Si la pantalla del mando muestra `NULL` al consultar el nombre Bluetooth (Encendido + M 3 s), el mando no tiene módulo BLE operativo |
| `Connection open error, status=133` en bucle | El calefactor no confirma el enlace BLE. (1) Reinicia el calefactor cortando la alimentación 12 V 10 s: su módulo Bluetooth puede quedarse "sordo" tras varios intentos fallidos. (2) Pon el ancho de canal de tu WiFi 2,4 GHz a 20 MHz en el router: un canal de 40 MHz sobre el canal 1 coincide con las frecuencias de anuncio BLE del calefactor. (3) Los YAML ya llevan `scan_parameters` con duty bajo (30/320 ms); el escaneo al 100 % por defecto ahoga la WiFi y estorba a las conexiones. (4) Si persiste, compila con `framework: type: arduino` (pila BLE usada por los proyectos de la comunidad que funcionan con estos calefactores) |
| La conexión BLE cae de vez en cuando (`reason 0x08`) y vuelve sola | Normal con WiFi y BLE compartiendo el mismo radio. El firmware reconecta automáticamente en unos 5 s; es habitual que el primer reintento tras la caída falle con `status=133` (el módulo del calefactor necesita un momento) y conecte al segundo. La telemetría se reanuda sola; no hay que hacer nada |
| `Temperatura del cuerpo` 0 °C y `Voltaje` 0 V con el calefactor en standby | Es lo que reporta el calefactor apagado en la trama AA66 (bytes de carcasa y voltaje a cero). Al encenderlo pasan a valores reales |
| `Nivel actual` 0 con el calefactor apagado | Diseño intencional: el "nivel activo" solo se muestra cuando el calefactor está en marcha (`st.power`). El nivel objetivo configurado se ve en el control `Nivel` |
| `Notificación no reconocida (13 bytes): AA 55 01 …` en los logs | Respuesta corta del calefactor a la lectura GATT periódica del sensor (polling de 60 s por defecto). Los YAML llevan `update_interval: never` en el `ble_sensor` para evitarla; si los avisos reaparecen tras tocar la configuración, revisa ese valor |
| La web va lentísima o `vevor-heater-1.local` no responde pero la IP sí | La WiFi del ESP32 está ahogada por los reintentos BLE (coexistencia en el mismo radio). Usa la IP directamente (`http://192.168.1.132`); se alivia al reducir el duty del escaneo BLE (`scan_parameters`) o cuando la conexión BLE se estabiliza |
| La app del móvil no conecta mientras está el ESP32 | Normal: solo se admite una conexión BLE. Alimenta/desconecta el ESP32 o desactiva temporalmente su BLE; la app no puede coexistir |
| `Notificación no reconocida` en logs | Llegan tramas que no son de la familia AA soportada, el dispositivo no es el calefactor o los UUIDs son otros. Anota el hex de `Última trama recibida`/logs y compáralo con nRF Connect; ajusta UUIDs o revisa la variante de protocolo |
| `BLE conectado` = ON pero `Telemetría al día` = OFF / `Detectando…` | No llegan notificaciones válidas: comprueba que `FFE1` notifica, que escribes el ping con el PIN correcto, que el calefactor responde en nRF Connect y que el MAC no es de otro dispositivo BLE parecido |
| Los comandos no cambian nada en el calefactor | PIN incorrecto (mira `heater_pin`), BLE desconectado, calefactor en protección/error, o el firmware ignora ese comando (nivel máximo 4/5 en algunas placas). Verifica el comando bruto en nRF Connect y los logs |
| La temperatura objetivo se queda en un valor raro | La UI trabaja en °C enteros (8–36). En AA66 de 48 B con byte 27 = 1 el calefactor usa °F y el firmware convierte; si tu unidad tiene el byte de unidad mal, la conversión puede fallar: revisa `Última trama recibida` |
| El nivel no sube de 4 o 5 | Limitación de la placa (marcador `0xF0` → máx. 4; `motherboard == 6` → máx. 5). La UI permite 1–10; usa el rango real de tu placa |
| El calefactor tarda en apagarse | Normal: tras apagar entra en `Enfriando` durante varios minutos para refrigerar la cámara de combustión |
| No abre `http://vevor-heater-1.local` | Usa la IP que muestran los logs o el router; en Windows instala Bonjour/mDNS o usa la IP. Comprueba que el PC/móvil está en la misma red 2,4 GHz (o conectado a la VPN) |
| No carga la UI web o no acepta la contraseña | Usuario `admin` y `web_password` de `secrets.yaml` (autenticación digest); si cambiaste el secreto, reflashea. Si el WiFi falla, conéctate al AP `Vevor-Heater-1` con `ap_password` y abre `http://192.168.4.1` |
| `Sincronizar hora` no hace nada | Solo se envía en protocolos de 48 bytes y con SNTP ya sincronizado; en clásicos el log indica que no aplica. Espera unos segundos tras conectar WiFi |
| Home Assistant no conecta | Host/IP correcta, puerto 6053, clave `api_encryption_key_1` o `_2` según la unidad; mismo segmento de red; el ESP32 debe estar encendido. La UI web funciona aunque HA no esté |
| Cambié la clave API y falla la OTA | La OTA cifrada usa la misma clave que la API. Actualiza una vez por USB con la nueva configuración y después vuelve a usar `-Ota` |
| Compilación lenta o disco lleno | La cadena ESP-IDF ocupa varios GB en `C:\ESPHome\idf`; puedes borrar esa carpeta si no la usas (se redescarga) o mover `ESPHOME_ESP_IDF_PREFIX` a otra unidad con espacio |

Para depurar a fondo, pon `logger: level: DEBUG` en el YAML, reflashea y revisa
los logs serie; incluyen las tramas hex recibidas (`vevor`), el estado de BLE y
los anuncios `ble_scan`.

---

## 9. Limitaciones y próximos pasos

- **Validación real**: telemetría validada contra un calefactor físico
  (variante **AA66 cifrado XOR**): `Protocolo detectado`, temperatura ambiente,
  objetivo, modo y error de la web coinciden con la unidad, y la reconexión
  automática recupera el enlace tras cada caída. Pendiente de verificar en
  marcha real: encendido/apagado remotos, cambio de modo/nivel/temperatura y
  los valores de cuerpo y voltaje con el calefactor encendido (en standby la
  trama los trae a 0).
- **Solo familia AA** (AA55/AA66, clásico/48 B, claro/XOR). Otras familias
  VEVOR/Sunster (ABBA/HeaterCC, Hcalory, CBFF/FEAA, FDIK, etc.) no están
  soportadas; si tu calefactor usa otra, envía el hex de las notificaciones para
  ampliar el parser.
- **Controles expuestos**: encendido, modo Nivel/Termostato, nivel, temperatura y
  sincronización de hora. No se exponen temporizador, Max Heat, ventilación,
  RF433, luz de fondo, offset ni CO (aunque parte de esos bytes ya se leen en
  `Status`).
- **Interfaz en °C**: aunque el calefactor AA66 use °F internamente, la UI
  muestra °C y convierte al enviar.
- **Sin TLS en la web local**: usa la VPN para acceso remoto y una red de
  confianza para la LAN; la UI tiene autenticación digest.
- **Plan B RF 433 MHz**: no implementado. Como alternativa al enlace BLE se
  podría usar un emisor/receptor de 433 MHz (por ejemplo CC1101) para clonar el
  mando RF del calefactor; el estado del RF433 del propio calefactor aparece en
  el byte 29 de las tramas de 48 bytes (`0x14`/`0x15`), pero el firmware actual
  no lo controla. El BLE sigue siendo la vía principal porque da telemetría
  completa y confirmación de estado.
- **Ampliaciones naturales**: añadir el temporizador (bytes 21–25), exposición de
  CO y versión de placa, selector de límite de nivel 4/5/10, botón Max Heat en
  placas compatibles, y un paquete de alertas por Telegram directamente desde
  ESPHome si no se usa Home Assistant.

---

## 10. Créditos y fuentes

Protocolo y comportamiento documentados a partir de estos proyectos públicos
(agradecimiento a sus autores):

- Spettacolo83 — `https://github.com/Spettacolo83/homeassistant-diesel-heater`
  (documentación de protocolos AA55/AA66, cifrado XOR, tablas de errores y
  comandos verificados contra APKs).
- spin877 — `https://github.com/spin877/Bruciatore_BLE` (YAML ESPHome base para
  VEVOR BLE con PIN 1234).
- atholbro — `https://github.com/atholbro/esp32-vevor-ble` (variante de tramas de
  48 bytes).
- espnomad — `https://github.com/espnomad/ESPHome-BLE-Dieselheater` (YAML
  simplificado con sustituciones y portal cautivo).
- Hilo de la comunidad de Home Assistant:
  `https://community.home-assistant.io/t/vevor-diesel-heater-control-development-in-progress/832159`

Documentación oficial de ESPHome: `https://esphome.io/` (componentes `ble_client`,
`esp32_ble_tracker`, `web_server`, `ota`, `api`, `mqtt`, `captive_portal`,
`sht3xd`, `bme280_i2c`).
