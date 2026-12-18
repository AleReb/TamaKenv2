# ESP32 MiniSystem GC9A01 1.28

Carpeta de investigacion y pruebas para placas redondas ESP32/ESP32-S3 con pantalla GC9A01 de 1.28 pulgadas.

## Estado actual confirmado

La placa que se esta probando no usa botones conectados directamente a GPIO del ESP32-S3. Los controles llegan por un expansor I2C `TCA6408`.

Hallazgos confirmados por Serial y por el documento `ESP32S3-128I80T系列开发板开发参考 V1.0`:

| Funcion | Valor confirmado |
| --- | --- |
| MCU | ESP32-S3 |
| Pantalla | GC9A01, 240x240, bus I80/8080 paralelo |
| I2C SDA | GPIO8 |
| I2C SCL | GPIO9 |
| Expansor GPIO | TCA6408 |
| Direccion TCA6408 | `0x20` |
| Touch | CST816/CST816S, direccion `0x15` |
| Touch RST | GPIO0 |
| Touch INT | TCA6408 `P0` |
| Boton superior | TCA6408 `P3`, LOW al presionar |
| Boton medio / power | TCA6408 `P4`, LOW al presionar |
| Boton inferior | TCA6408 `P5`, LOW al presionar |
| TCA6408 INT | GPIO45 |
| Estado presionado | LOW |
| Estado base observado | `10111111` |

El TCA6408 solo reporta `pressed/released`; no entrega coordenadas. Las coordenadas deben venir desde el controlador touch, probablemente `CST816`/`CST816S` en el mismo bus I2C.

El boton central sirve para encender/apagar el sistema a nivel de hardware: una pulsacion larga de 3 segundos enciende o apaga la placa. Tambien puede leerse como boton normal por TCA6408 `P4` mientras el sistema esta encendido. El documento indica que se pueden puentear pads `ON` para que la placa encienda automaticamente al recibir energia, anulando la necesidad del boton de power.

Sketches recomendados para esta placa:

| Proposito | Sketch |
| --- | --- |
| Escanear I2C y detectar TCA6408 | `esp32s3_128i80t_i2c_tca6408_debug/esp32s3_128i80t_i2c_tca6408_debug.ino` |
| Probar botones confirmados del TCA6408 | `esp32s3_128i80t_tca6408_buttons/esp32s3_128i80t_tca6408_buttons.ino` |
| Probar coordenadas touch CST816 | `esp32s3_128i80t_touch_cst816_debug/esp32s3_128i80t_touch_cst816_debug.ino` |
| Prueba general pantalla + SD + parlante + botones | `esp32s3_128i80t_full_hardware_test/esp32s3_128i80t_full_hardware_test.ino` |

## Referencias del vendedor

```text
https://es.aliexpress.com/item/1005006306530830.html?gatewayAdapt=glo2esp
```

Manual del usuario compartido por el vendedor:

```text
https://ae-pic-a1.aliexpress-media.com/kf/S41769229d4634a8b8bcaeb84f3565a14O.pdf
```

La imagen del esquema enviada por el vendedor esta guardada como referencia editable en:

```text
assets/vendor_schematic_reference.svg
```

> Nota: la referencia se redibujo desde la imagen enviada en el chat, porque el archivo original adjunto no esta disponible como archivo local dentro de esta sesion.

## Hardware observado

- Tipo de producto: placa de desarrollo ESP32-TFT.
- MCU: ESP32 MiniSystem, doble nucleo, hasta 240 MHz.
- Flash: 16 MB.
- PSRAM: 8 MB fisicos; la descripcion indica que la version actual de ESP32 solo usa 4 MB.
- Antena: integrada.
- Wireless: WiFi 2.4 GHz y Bluetooth-compatible.
- Pantalla: TFT IPS redonda de 1.28 pulgadas con controlador GC9A01.
- Resolucion: `240x240`.
- Color: 65K colores.
- Bus de pantalla: SPI entre el ESP32 y el GC9A01.
- Alimentacion:
  - USB-C.
  - Bateria LiPo 3.7 V.
  - Entrada por USB 5 V o bateria 3.7 V. La bateria debe ser de litio 3.7 V.
  - Cargador de bateria integrado.
  - Regulador 3V3.
- Consumo: depende del codigo; la descripcion indica que normalmente no supera `100 mA`.
- Control:
  - Boton de encendido / apagado por power switch.
  - Dos botones laterales definidos por usuario.
  - Pads en ambos lados de los botones para soldar botones externos si la carcasa necesita pulsadores mas grandes.
- Almacenamiento:
  - Lector TF / microSD integrado.
- Interfaz de descarga:
  - USB-C para alimentacion, carga, descarga de programas y comunicacion serial.
- Montaje:
  - Columnas de cobre M2.
- Tamano de referencia:
  - `41 mm x 37 mm` sin tarjeta insertada.
  - `41 mm x 44 mm` con tarjeta insertada.

## Energia y bateria

- El puerto USB-C puede usarse para alimentar la placa, cargar la bateria, subir programas y comunicar por serial.
- El vendedor recomienda usar un puerto USB 3.0 o cargador de telefono para evitar reinicios por falta de corriente, especialmente con WiFi o Bluetooth activo.
- El chip de carga soporta hasta `500 mA`, pero la placa limita por defecto la carga cerca de `300 mA` para reducir calor y proteger baterias pequenas.
- No se recomienda aumentar la corriente de carga salvo que se reemplace la resistencia adecuada y se acepte mas temperatura.
- La medicion de bateria usa dos resistencias como divisor de voltaje hacia el puerto `0` del ESP32, segun la descripcion del vendedor.
- Para reducir consumo por defecto, la lectura de bateria requiere habilitar la funcion cerrando/soldando el jumper pad correspondiente.

## Compatibilidad del pinout

Durante la investigacion aparecieron dos familias de placas con apariencia similar pero pinouts distintos.

### Hipotesis antigua: ESP32 MiniSystem no S3

La imagen del pinout con `BLK=GPIO32`, `CS=GPIO5`, `DC=GPIO27`, `RES=GPIO33`, `SDA=GPIO15`, `SCL=GPIO14` corresponde a otra variante o a informacion incompleta para la placa probada.

Los sketches antiguos se mantienen como referencia, pero no son el punto de partida recomendado para la placa ESP32-S3 con TCA6408.

### Pinout descartado para esta placa

```text
GPIO10/GPIO11/GPIO9/GPIO8/GPIO14/GPIO2
```

Ese pinout corresponde a otra familia `ESP32-S3-Touch-LCD-1.28` y no debe usarse para esta placa salvo que el hardware sea explicitamente ese modelo.

## Pines de pantalla segun esquema del vendedor

Estos pines aparecen en la imagen del pinout del vendedor.

| Senal TFT | GPIO ESP32 |
| --- | --- |
| BLK | GPIO32 |
| CS | GPIO5 |
| DC | GPIO27 |
| RES | GPIO33 |
| SDA / MOSI | GPIO15 |
| SCL / SCLK | GPIO14 |
| GND | GND |
| VCC | 3V3 |

Para la placa `ESP32S3-128I80T` probada, el PDF oficial corrige esto: la pantalla GC9A01 no va por SPI, sino por bus I80/8080 paralelo:

| Senal LCD I80 | GPIO ESP32-S3 |
| --- | --- |
| D0-D7 | GPIO10-GPIO17 |
| RST | GPIO21 |
| WRB / WR | GPIO3 |
| RS / DC | GPIO18 |
| CS | GPIO2 |
| BLK / Backlight | GPIO42 |

El ejemplo del PDF usa `Arduino_GFX_Library`:

```cpp
Arduino_DataBus *bus = new Arduino_ESP32LCD8(
  18 /* DC */, 2 /* CS */, 3 /* WR */, -1 /* RD */,
  10 /* D0 */, 11 /* D1 */, 12 /* D2 */, 13 /* D3 */,
  14 /* D4 */, 15 /* D5 */, 16 /* D6 */, 17 /* D7 */
);
Arduino_GFX *gfx = new Arduino_GC9A01(bus, 21 /* RST */, 0, true);
```

En la libreria instalada localmente se uso `Arduino_ESP32PAR8`, que compila con los mismos pines.

## Botones y controles de la hipotesis antigua

| Funcion en imagen | GPIO / uso |
| --- | --- |
| Boton lateral superior | GPIO19 |
| Boton lateral inferior | GPIO4 |
| Power on/off | Interruptor de alimentacion, no es GPIO de usuario |

Estos pines no funcionaron para la placa probada. En la placa ESP32-S3 actual, los botones confirmados estan en el `TCA6408` por I2C, no en `GPIO19`/`GPIO4`.

## FPC I/O

| Pin FPC | Funcion |
| --- | --- |
| IO26 | U1_TX |
| IO25 | U1_RX |
| IO22 | IIC_SCL |
| IO21 | IIC_SDA |
| IO15 | IO23, segun rotulo del vendedor |
| IO14 | IO18, segun rotulo del vendedor |
| 3V3 | 3V3 |
| GND | GND |

La tabla del FPC de la imagen tiene rotulos poco claros en dos filas (`IO15/IO23` e `IO14/IO18`). Conviene confirmarlas con continuidad antes de usar esos pines para perifericos externos.

## microSD

| Senal microSD | GPIO |
| --- | --- |
| DATA3 / CS | GPIO13 |
| CMD / MOSI | GPIO15 |
| VDD | 3V3 |
| CLK / SCLK | GPIO14 |
| VSS | GND |
| DATA0 / MISO | GPIO2 |

Importante: la microSD comparte `GPIO15` y `GPIO14` con la pantalla (`SDA/MOSI` y `SCL/SCLK`). Eso es normal si se usa el mismo bus SPI, pero cada dispositivo debe tener su propio `CS`: pantalla en `GPIO5`, microSD en `GPIO13`.

Para la placa `ESP32S3-128I80T`, el PDF oficial indica otro pinout de TF/microSD por SPI:

| Senal TF/SD | GPIO ESP32-S3 |
| --- | --- |
| CS | GPIO40 |
| CLK / SCK | GPIO41 |
| MOSI | GPIO47 |
| MISO | GPIO48 |

## Audio IIS/I2S

El parlante usa amplificador `MAX98357` por I2S. El documento recomienda parlante de `8 ohm`.

| Senal I2S speaker | GPIO ESP32-S3 |
| --- | --- |
| WS / LRCLK | GPIO4 |
| BCLK | GPIO5 |
| DIN | GPIO7 |

El microfono `ICS43434` comparte `WS=GPIO4` y `BCLK=GPIO5`, con `DOUT=GPIO6`.

## Bateria

La medicion de bateria usa divisor de dos resistencias `100K` hacia `GPIO1`.

## Pines pendientes de confirmar

La imagen confirma pantalla, botones laterales, FPC y microSD. Quedan estas dudas:

| Funcion | Estado |
| --- | --- |
| Bateria ADC | Descripcion indica puerto `0` del ESP32, habilitado por jumper pad. Confirmar si corresponde a GPIO0/ADC en el manual o con multimetro. |
| Sensor tactil | La imagen no muestra pines de touch. Puede que esta variante no exponga touch o que el touch use otro conector/controlador. |
| SPK / parlante | En la foto se ve marcado `SPK`, pero la tabla enviada no indica su GPIO. |

## Sketch de prueba

Abrir este archivo en Arduino IDE:

```text
esp32_minisystem_gc9a01_test/esp32_minisystem_gc9a01_test.ino
```

Librerias necesarias:

- Soporte ESP32 para Arduino.
- `Adafruit GFX Library`.
- `Adafruit GC9A01A`.

La prueba hace lo siguiente:

- Enciende el backlight.
- Inicializa SPI con los pines de la tabla.
- Inicializa la pantalla GC9A01 en `240x240`.
- Dibuja barras de color, circulos y contador.
- Imprime estado por Serial a `115200` baudios.
- Lee ADC de bateria si el jumper esta cerrado y `BATTERY_ADC_PIN` coincide con la placa.
- Lee los botones laterales en `GPIO19` y `GPIO4`.

## Criterios de exito

1. La pantalla se ilumina.
2. Aparecen barras de color y un contador.
3. El monitor serial imprime `Display initialized`.
4. El contador cambia cada segundo.
5. Al presionar los botones laterales, el texto cambia entre `pressed` y `released`.

Si la pantalla queda blanca o negra, revisar primero `TFT_SCLK`, `TFT_MOSI`, `TFT_CS`, `TFT_DC`, `TFT_RST` y `TFT_BL` en el sketch de prueba.

## Sketch de diagnostico sin pantalla

Si la pantalla no muestra nada, cargar primero:

```text
esp32_minisystem_board_debug/esp32_minisystem_board_debug.ino
```

Este diagnostico no inicializa el GC9A01. Sirve para probar la placa aunque el display este negro:

- Mantiene el backlight en `GPIO32` encendido en modo seguro.
- Lee boton lateral superior en `GPIO19`.
- Lee boton lateral inferior en `GPIO4`.
- Deja bateria por `GPIO0` desactivada por defecto para evitar problemas de arranque.
- Deja microSD desactivada por defecto para evitar conflictos con el bus SPI al diagnosticar resets.
- Imprime estados por Serial a `115200`.

El sketch incluye estas banderas para activar pruebas una por una:

```cpp
#define ENABLE_BACKLIGHT_BLINK 0
#define ENABLE_BATTERY_ADC    0
#define ENABLE_SD_TEST        0
```

No actives microSD o ADC hasta confirmar que el modo seguro no reinicia la placa.

Si este sketch imprime por Serial y los botones responden, el ESP32 esta funcionando y el problema queda acotado al display, backlight, libreria o inicializacion SPI del GC9A01.

## Sketch minimo solo botones para ESP32-S3

Si la placa sigue reiniciandose, cargar este sketch minimo:

```text
esp32s3_buttons_only_debug/esp32s3_buttons_only_debug.ino
```

Este sketch no toca pantalla, backlight, SD, ADC ni SPI. Por defecto solo activa `GPIO4`.

```cpp
#define ENABLE_BUTTON_GPIO4  1
#define ENABLE_BUTTON_GPIO19 0
```

En ESP32-S3, `GPIO19` puede estar asociado al USB nativo en algunas placas. Si estas programando o leyendo Serial por USB nativo, no actives `GPIO19` hasta confirmar que `GPIO4` funciona estable.

## Investigacion ESP32S3-128I80T / TCA6408

La placa de la foto inicial parece ser otra variante: `ESP32S3-128I80T`. En listados publicos aparece con chip expansor `TCA6408` para ahorrar pines GPIO. Si esa es tu placa, los botones pueden estar conectados al expansor I2C y no directamente a `GPIO4`/`GPIO19`.

Para esa hipotesis, usar:

```text
esp32s3_128i80t_i2c_tca6408_debug/esp32s3_128i80t_i2c_tca6408_debug.ino
```

Este sketch no toca pantalla, SPI, SD, ADC ni backlight. Solo:

- prueba I2C en `GPIO6/GPIO7`,
- prueba I2C en `GPIO7/GPIO8`,
- prueba I2C en `GPIO8/GPIO9`,
- prueba I2C en `GPIO21/GPIO22`,
- busca `TCA6408` en `0x20` y `0x21`,
- configura el expansor como entradas,
- imprime que bit cambia al presionar botones.

Nota: el ESP32-S3 no tiene pines I2C fijos a nivel de chip; el bus I2C puede rutearse por la matriz GPIO. Los "defaults" dependen de la variante seleccionada en Arduino o del diseno de la placa. Por eso este diagnostico prueba varios pares candidatos.

Si al presionar un boton aparece algo como `P3 -> LOW`, entonces ese boton esta en el pin P3 del TCA6408, no en un GPIO directo del ESP32-S3.

### Resultado confirmado

Con la placa probada, el bus correcto es:

| Funcion | Valor |
| --- | --- |
| I2C SDA | GPIO8 |
| I2C SCL | GPIO9 |
| TCA6408 address | `0x20` |

Bits del TCA6408 que cambiaron al presionar controles:

| Bit TCA6408 | Estado presionado |
| --- | --- |
| P0 | LOW |
| P3 | LOW |
| P4 | LOW |
| P5 | LOW |

El estado base observado fue `10111111`; `P6` aparece en LOW fijo, por lo que no debe tratarse como boton sin mas pruebas.

Para probar solo los botones confirmados:

```text
esp32s3_128i80t_tca6408_buttons/esp32s3_128i80t_tca6408_buttons.ino
```

## Touch capacitivo y coordenadas

El TCA6408 solo entrega estados digitales de botones. No entrega coordenadas.

Para coordenadas del touch, la variante touch de estas placas suele usar controlador `CST816`/`CST816S` por I2C. Con el bus ya confirmado en `GPIO8/GPIO9`, usar:

```text
esp32s3_128i80t_touch_cst816_debug/esp32s3_128i80t_touch_cst816_debug.ino
```

Este sketch busca `CST816` en `0x15` y, si lo encuentra, imprime:

```text
Touch pressed points=1 x=<0..239> y=<0..239>
```

Si muestra `pressed` pero `x/y` quedan siempre en `0`, `65535` o fuera de rango, copiar el escaneo I2C completo y las lineas de touch para ajustar el driver al controlador exacto de la placa.

## Prueba general

Sketch:

```text
esp32s3_128i80t_full_hardware_test/esp32s3_128i80t_full_hardware_test.ino
```

Prueba:

- Pantalla GC9A01 por I80/8080 paralelo.
- Backlight en `GPIO42`.
- TCA6408 en `0x20`.
- Botones `P3` superior, `P4` medio/power, `P5` inferior.
- Touch CST816 en `0x15`.
- SD/TF por SPI `CS=40`, `SCK=41`, `MOSI=47`, `MISO=48`.
- Parlante MAX98357 por I2S `WS=4`, `BCLK=5`, `DIN=7`.
- Bateria por ADC `GPIO1`.

Nota sobre pantalla: la version `v0.1-128i80t-full-hw` redibujaba toda la pantalla periodicamente y por eso podia verse parpadeo. Desde `v0.2-128i80t-full-hw` la UI se dibuja una vez y solo se actualizan las lineas de texto.

Desde `v0.3-128i80t-touch-coordinates`, el test general conserva y muestra la ultima coordenada valida del CST816. Durante el toque indica `PRESSED X=... Y=...` en pantalla y por Serial; al soltar indica `RELEASED` sin borrar las coordenadas.

Desde `v0.4-128i80t-sprites-audio`, el test carga desde LittleFS los cuatro sprites RGB565 `120x130` de `data/cat` y los conserva en RAM. Si cargan correctamente, la vista de sprites aparece al iniciar:

- `P3`: sprite anterior y sonido descendente.
- `P4`: alterna entre la vista de sprites y el diagnostico. Una pulsacion larga de aproximadamente 3 segundos sigue siendo el control fisico de apagado.
- `P5`: sprite siguiente y sonido ascendente.
- El audio I2S usa una onda senoidal con ataque y caida para evitar el sonido aspero de la onda cuadrada inicial.

El GC9A01 no contiene memoria para archivos de sprites. Los archivos se guardan en la flash del ESP32-S3 mediante LittleFS, se cargan a RAM al iniciar y despues se envian al GC9A01 por el bus I80.

Antes de probar los sprites hay que cargar tambien la carpeta `data` del sketch mediante la herramienta de carga LittleFS correspondiente al IDE. Cargar solamente el `.ino` deja el programa funcionando, pero mostrara `Sprites: FAIL`.

Desde `v0.5-128i80t-microphone`, `P4` recorre tres vistas: `SPRITE`, `STATUS` y `MIC`. La vista `MIC` prueba el ICS43434 con `WS=GPIO4`, `BCLK=GPIO5` y `DOUT=GPIO6`, mostrando una barra de nivel, porcentaje y pico por pantalla y Serial. Hablar, soplar suavemente o aplaudir cerca debe producir un aumento visible.

El microfono y el MAX98357 comparten los relojes I2S en `GPIO4/GPIO5`. Por eso, mientras esta abierta la vista `MIC`, el parlante queda temporalmente desactivado. Al cambiar de vista el test reinstala automaticamente el modo de salida y vuelve a habilitar los sonidos.

Desde `v0.6-128i80t-voice-recorder`, la vista `MIC` tambien funciona como grabadora de voz:

- `P3`: inicia la grabacion; otra pulsacion la detiene.
- `P5`: reproduce la ultima grabacion por el parlante MAX98357.
- `P4`: detiene la grabacion si esta activa y vuelve a la siguiente vista.
- Duracion maxima: 5 segundos a 16 kHz.
- El audio se guarda temporalmente en PSRAM, o en RAM normal si PSRAM no esta disponible. Se pierde al reiniciar.

Durante la reproduccion, el test cambia I2S desde el ICS43434 al MAX98357 y al terminar restaura automaticamente el microfono.

El volumen de salida se configura cerca del limite PCM de 16 bits (`32000`) y la grabacion usa ganancia digital `x4` con saturacion. Estos valores estan definidos como `SPEAKER_TONE_MAX_AMPLITUDE` y `VOICE_PLAYBACK_GAIN`. Una ganancia mayor puede causar recorte, distorsion, consumo elevado y calentamiento. Usar el parlante de `8 ohm` recomendado para la placa.

Desde `v0.9-128i80t-touch-fix`, el touch CST816 se consulta directamente cada 20 ms y no depende solamente del pulso `P0` del TCA6408. La lectura usa el bloque completo `0x01..0x06`: gesto, cantidad de dedos y coordenadas. Serial muestra `PRESSED/RELEASED`, `points`, `X`, `Y`, gesto y estado de `TCA_P0`.

Desde `v1.4-128i80t-full-touch-integrated`, la prueba completa usa la misma
secuencia validada por `esp32s3_128i80t_touch_only`: captura la interrupcion
compartida en `GPIO45`, lee primero el reporte CST816S y despues consulta el
TCA6408. El toque se considera activo con coordenadas validas y `points > 0` o
evento CST816S `DOWN/CONTACT`, lo que cubre controladores que mantienen
`points=0`.

Desde `v1.5-128i80t-touch-poll-first`, el sondeo periodico del CST816S tambien
se ejecuta antes de leer el TCA6408. Esto evita perder el reporte tactil cuando
las tareas de pantalla, SD o audio retrasan la atencion de la interrupcion.

Desde `v0.7-128i80t-rgb`, el test tambien controla los dos LEDs RGB WS2812 integrados:

- Datos WS2812: `GPIO46`.
- Cantidad: 2 LEDs.
- Orden de color: `GRB`, frecuencia `800 kHz`.
- Brillo limitado para reducir consumo y calentamiento.
- En reposo alternan colores diferentes para confirmar que funcionan ambos LEDs.
- Durante la grabacion quedan rojos.
- Durante la reproduccion quedan cian.
- La vista `STATUS` muestra `RGB: OK`.

Nota sobre SD: la prueba intenta montar la tarjeta en `80`, `40`, `20`, `10` y `1 MHz`, porque el ejemplo del vendedor usa `80 MHz` pero algunas tarjetas/adaptaciones pueden necesitar menor velocidad. Si sigue en `SD: FAIL`, revisar formato FAT32/exFAT, insercion fisica y que la tarjeta soporte modo SPI.

Compilacion verificada localmente con:

```powershell
arduino-cli compile --fqbn esp32:esp32:esp32s3 .\esp32_minisystem_gc9a01\esp32s3_128i80t_full_hardware_test
```

Resultado: compila OK con core `esp32:esp32 2.0.17` y `GFX Library for Arduino 1.2.3`.

Con core `esp32_board_1:esp32 3.2.0` la compilacion local falla por incompatibilidad de la libreria Arduino_GFX instalada (`Arduino_ESP32LCD16.h`/`Arduino_ESP32RGBPanel.h`). El PDF recomienda usar la version empaquetada de `Arduino_GFX_Library 1.4.7`; si se usa core 3.x conviene actualizar esa libreria o usar el paquete del vendedor.
