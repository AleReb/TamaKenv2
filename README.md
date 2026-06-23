# TamaKen

Proyecto de mascota virtual para una placa LilyGO/TTGO T-Display V1.8 con pantalla ST7789. El repositorio contiene un conversor de imagenes PNG a sprites RAW RGB565 y un sketch de Arduino que muestra una animacion de 4 frames en la pantalla, con control por botones y sonido por buzzer pasivo.

## Estructura

```text
TamaKen/
+-- python_Converter/
|   +-- Converter_raw.py
|   +-- png/
|   |   +-- cat00.png
|   |   +-- cat01.png
|   |   +-- cat02.png
|   |   +-- cat03.png
|   +-- data/cat/
|   |   +-- cat00.raw
|   |   +-- cat01.raw
|   |   +-- cat02.raw
|   |   +-- cat03.raw
|   +-- preview_4frames_120x130.png
|   +-- source_sheet.png
+-- lilYGO_T_Display/
|   +-- lilYGO_T_Display.ino
|   +-- data/cat/
|       +-- cat00.raw
|       +-- cat01.raw
|       +-- cat02.raw
|       +-- cat03.raw
+-- esp32_minisystem_gc9a01/
    +-- README.md
    +-- assets/vendor_schematic_reference.svg
    +-- esp32_minisystem_gc9a01_test/
        +-- esp32_minisystem_gc9a01_test.ino
    +-- esp32s3_128i80t_i2c_tca6408_debug/
        +-- esp32s3_128i80t_i2c_tca6408_debug.ino
    +-- esp32s3_128i80t_tca6408_buttons/
        +-- esp32s3_128i80t_tca6408_buttons.ino
    +-- esp32s3_128i80t_touch_cst816_debug/
        +-- esp32s3_128i80t_touch_cst816_debug.ino
    +-- esp32s3_128i80t_full_hardware_test/
        +-- esp32s3_128i80t_full_hardware_test.ino
```

## Componentes

- `python_Converter/`: herramienta para convertir imagenes `cat*.png` a archivos `.raw` en formato RGB565.
- `python_Converter/png/`: frames fuente en PNG.
- `python_Converter/data/cat/`: salida generada por el conversor.
- `lilYGO_T_Display/`: sketch de Arduino para la placa TTGO T-Display.
- `lilYGO_T_Display/data/cat/`: archivos RAW que se suben a LittleFS.
- `esp32_minisystem_gc9a01/`: investigacion y pruebas para placa redonda ESP32-S3/GC9A01. Hallazgo actual: pantalla GC9A01 por I80, botones por expansor I2C `TCA6408` en `SDA=GPIO8`, `SCL=GPIO9`, direccion `0x20`; touch CST816 en `0x15`; SD por SPI; parlante MAX98357 por I2S. Incluye sketches de diagnostico y prueba general.

## Hardware esperado

- LilyGO/TTGO T-Display V1.8 con ESP32.
- Pantalla ST7789 integrada, resolucion nativa `135x240`, usada en rotacion horizontal `240x135`.
- Dos botones integrados:
  - `BUTTON1`: GPIO 35.
  - `BUTTON2`: GPIO 0.
- Buzzer pasivo opcional en GPIO 25.

No conectes un parlante de 8 ohm directamente al GPIO 25. El sketch esta pensado para un buzzer pasivo.

## Nuevo hardware en prueba

Se agrego una carpeta separada para el modulo ESP32 MiniSystem con pantalla redonda GC9A01 de 1.28 pulgadas:

```text
esp32_minisystem_gc9a01/
```

Antes de portar la mascota completa, usa el sketch de prueba:

```text
esp32_minisystem_gc9a01/esp32_minisystem_gc9a01_test/esp32_minisystem_gc9a01_test.ino
```

La referencia visual del esquema del vendedor esta en:

```text
esp32_minisystem_gc9a01/assets/vendor_schematic_reference.svg
```

Manual del vendedor:

```text
https://ae-pic-a1.aliexpress-media.com/kf/S41769229d4634a8b8bcaeb84f3565a14O.pdf
```

## Formato de sprites

El sketch carga 4 archivos desde LittleFS:

```text
/cat/cat00.raw
/cat/cat01.raw
/cat/cat02.raw
/cat/cat03.raw
```

Cada frame debe cumplir:

- Tamano: `120x130` pixeles.
- Formato: RGB565.
- Orden de bytes: little-endian.
- Peso esperado por archivo: `120 * 130 * 2 = 31200` bytes.
- Color transparente: magenta RGB565 `0xF81F`, generado desde RGB `255, 0, 255`.

El conversor reemplaza pixeles PNG con alpha menor a `128` por magenta para simular transparencia. En el sketch, ese color se cambia por el color de fondo del panel.

## Requisitos de software

### Python

- Python 3.
- Pillow.

Instalacion:

```powershell
pip install pillow
```

### Arduino

Configura el entorno Arduino para ESP32 e instala estas librerias:

- `Adafruit GFX Library`.
- `Adafruit ST7789`.
- Soporte ESP32 para Arduino.
- Herramienta para subir datos LittleFS al ESP32, segun tu IDE o flujo de trabajo.

## Convertir PNG a RAW

Desde la carpeta `python_Converter`:

```powershell
cd python_Converter
python Converter_raw.py
```

El script busca archivos con nombre `cat*.png` en:

```text
python_Converter/png/
```

Y genera los RAW en:

```text
python_Converter/data/cat/
```

Salida esperada por cada frame:

```text
Converted png/cat00.png -> data/cat/cat00.raw (31200 bytes)
```

## Actualizar los sprites del sketch

Despues de convertir, copia los `.raw` generados desde:

```text
python_Converter/data/cat/
```

hacia:

```text
lilYGO_T_Display/data/cat/
```

Ejemplo en PowerShell desde la raiz del proyecto:

```powershell
Copy-Item .\python_Converter\data\cat\*.raw .\lilYGO_T_Display\data\cat\ -Force
```

## Subir a la placa

1. Abre `lilYGO_T_Display/lilYGO_T_Display.ino` en Arduino IDE.
2. Selecciona una placa ESP32 compatible con TTGO T-Display.
3. Sube primero la carpeta `data/` a LittleFS.
4. Sube el sketch a la placa.
5. Abre el monitor serial a `115200` baudios para revisar el estado.

El sketch imprime periodicamente el estado de:

- pantalla,
- backlight,
- LittleFS,
- sprites cargados,
- botones,
- buzzer,
- frame actual.

## Uso

Al iniciar, el sketch monta LittleFS, carga los 4 sprites a RAM y dibuja la interfaz.

- `BUTTON1`: frame anterior.
- `BUTTON2`: frame siguiente.
- Al cambiar frame se actualiza el mensaje superior.
- `BUTTON1` reproduce un beep corto.
- `BUTTON2` reproduce una melodia corta no bloqueante.

Mensajes por frame:

- `cat00.raw`: `Hello! idle frame`.
- `cat01.raw`: `Blink animation frame`.
- `cat02.raw`: `Paw wave!`.
- `cat03.raw`: `Sleepy mode Zzz`.

## Pines principales

```cpp
#define TFT_MOSI 19
#define TFT_SCLK 18
#define TFT_CS   5
#define TFT_DC   16
#define TFT_RST  23
#define TFT_BL   4

#define BUTTON1 35
#define BUTTON2 0

#define ADC_IN    34
#define ADC_POWER 14

#define BUZZER_PIN 25
```

## Solucion de problemas

### La pantalla muestra "No sprites loaded"

Verifica que los archivos existan en LittleFS con estas rutas exactas:

```text
/cat/cat00.raw
/cat/cat01.raw
/cat/cat02.raw
/cat/cat03.raw
```

Tambien confirma que cada archivo pese `31200` bytes.

### LittleFS no monta

Revisa que la particion de memoria seleccionada soporte filesystem y que hayas subido la carpeta `data/` antes de ejecutar el sketch.

### Los colores se ven incorrectos

El conversor escribe RGB565 en little-endian. Si reemplazas el conversor o generas los RAW con otra herramienta, manten el mismo orden de bytes.

### No hay sonido

Confirma que el buzzer pasivo este conectado al GPIO 25 y a GND. El sketch usa PWM con `ledcWriteTone`.

## Autor

Alejandro Rebolledo  
arebolledo@udd.cl
