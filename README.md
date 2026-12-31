# Karakuri: juegos 2D

![Karakuri](docs/preview.png)

Plugin `karakuri` de la VM: sprites con la GPU, lógica a pasos fijos y
teclado, en una ventana de Trama. La interfaz (marcador, menús) es una vista
de Trama normal que se dibuja encima del juego.

```js
!# import "karakuri"
!# import "trama"
var ship = karakuri.pixels([".w.", "www", "w.w"], {w: "#dfe8ff"});
var x = 200;
var score = 0;

function update(dt) {                       // 120 veces por segundo
    if (karakuri.down("Left")) x -= 300 * dt;
    if (karakuri.down("Right")) x += 300 * dt;
    if (karakuri.pressed("Space")) score += 1;
}
function draw() { karakuri.sprite(ship, x, 250, 0, 8); }
function Hud() { return <column p-4><text size="20">Score {score}</text></column>; }

karakuri.window(Hud, {title: "Ship", width: 400, height: 300, update, draw});
```

Ejemplos: `examples/` (`breakout.pz`, un juego completo; `worm.pz`, gusanos con
redes neuronales que aprenden a competir; `particles.pz`, nubes de partículas que chocan; `swarm.pz`,
miles de sprites y cuánto tardan).

## Funciones

| Función | Qué hace |
|---|---|
| `karakuri.window(vista, opciones)` | Abre el juego y espera a que se cierre. `vista` puede ser `null`. Opciones: `update(dt)`, `rate` (pasos por segundo, 120), `draw(blend)`, `background`, `world` y `fit` (abajo), `vsync` (`false`: sin esperar al monitor), `max_fps`, y las de `trama.window` |
| `karakuri.image(ruta, {smooth})` | Carga un PNG o JPEG (relativo al script) y da su sprite. `smooth: false`: píxeles nítidos al ampliar |
| `karakuri.pixels(filas, colores)` | Un sprite dibujado con texto; lo que no tiene color es transparente |
| `karakuri.cut(sprite, x, y, w, h)` | Un trozo como otro sprite (hojas de sprites). Los trozos de una imagen se pintan juntos |
| `karakuri.size(sprite)` | `{width, height}` |
| `karakuri.sprite(id, x, y, angle, scale, opacity, tint)` | Un sprite con el centro en `x, y`; ángulo en radianes |
| `karakuri.sprites(id, xs, ys, angles, scales, opacities)` | Muchos de una vez: listas (las tres últimas, o un número para todos) |
| `karakuri.rect(x, y, w, h, color, opacity)` | Un rectángulo desde su esquina |
| `karakuri.circle(x, y, radius, color, opacity)` | Un círculo |
| `karakuri.line(x1, y1, x2, y2, width, color, opacity)` | Una línea |
| `karakuri.camera(x, y, zoom)` | Lo siguiente se ve con ese punto en el centro; sin argumentos, las coordenadas del mundo |
| `karakuri.view()` | `{width, height}`: cuánto mundo se ve |
| `karakuri.down(tecla)`, `pressed`, `released` | Pulsada ahora; se pulsó o se soltó (una vez, en el paso siguiente) |
| `karakuri.mouse()` | `{x, y, down, pressed}` |
| `karakuri.stats()` | `{fps, frame_ms, slow_ms, worst_ms, frames, updates, sprites, draw_calls, width, height}`; vale también tras cerrar |

El juego tiene su propio tamaño, `world: {width, height}` (si no se da, el
`width` y `height` de la ventana), y se amplía para llenar la ventana aunque
el escritorio la cambie. Con `fit: "contain"` (lo normal) se ve entero y
centrado; con `"expand"` no sobra nada: se ve más mundo a lo ancho o a lo
alto, y `karakuri.view()` dice cuánto; con `"none"` no se amplía. El ratón
también va en unidades del juego; la interfaz de Trama, en las de la ventana.

Los colores son `"#rrggbb"` o un número `0xRRGGBB`. Dibujar solo se puede
dentro de `draw`. `blend` (0 a 1) es cuánto se ha avanzado hacia el paso siguiente:
sirve para suavizar el movimiento si la pantalla va más rápido que `rate`.

## Cómo funciona

- **No enlaza Trama ni SDL.** Llama a `trama_open_window` (`include/trama_window.h` de
  Trama; otra carpeta, con `-DKARAKURI_TRAMA_INCLUDE`), que abre la ventana con su vista, sus
  opciones y una capa: el juego. Trama pinta la interfaz en una textura transparente, que
  solo se repinta si cambia (`src/gl_layer.c` de Trama), y la mezcla encima.
- **Pasos fijos** (`src/timing.c`): como mucho 8 por frame. Si el juego no da
  más de sí, va más lento en vez de atascarse.
- **Dibujo** (`src/batch.c`): los sprites seguidos de la misma imagen son una
  sola llamada a OpenGL (instancias).
- **Imágenes** (`src/images.c`): `libs/stb/stb_image.h`. Se suben a la GPU al
  usarlas por primera vez y duran hasta que acaba el programa.

## Velocidad

`swarm.pz` en release, 1280×720 sin vsync, Iris Xe con batería: 2000 sprites,
1600-2400 FPS (el 1 % más lento, menos de 4 ms); 10 000, unos 250; 50 000,
unos 6. El límite es mover los datos en el `.pz` (~0,4 µs por nave y paso;
ahí el JIT no gana nada), no dibujarlos.

## Compilar

Se compila con el SDK de Kintsugi (`docs/vm/SDK.md` de Kintsugi), sin su código:

```sh
cmake --preset debug-asan && cmake --build --preset debug-asan && ctest --preset debug-asan
cmake --install out/build/debug-asan    # deja el plugin en ese Kintsugi
```

Los presets (`debug-asan`, `debug-tsan`, `release`) usan el Kintsugi de
`~/Desktop/Kintsugi/out/build/<preset>`; otro, con `-DKintsugi_DIR=/ruta`. Para
abrir un juego hace falta también el plugin de Trama.

## Pruebas

- `KarakuriCoreTests` (`tests/core_test.c`): lo que no necesita ventana.
- `KarakuriGames` (`tests/scripts/run.sh`): un juego con teclas grabadas, sin
  pantalla y con la GPU (compara los colores de una captura). `KarakuriExamples` abre los de
  `examples/`, y `KarakuriShapes` prueba `worm.pz` con redes de otras capas y con bloques de código, y `KarakuriLab`, con un laboratorio que las cambia en marcha, como partinIde.
- `KARAKURI_FRAME_TIME=0.016667` hace que cada frame cuente eso: el
  resultado no depende de la máquina. `TRAMA_INPUT` acepta `hold` y
  `release` para dejar una tecla pulsada. `TRAMA_VSYNC=0` apaga el vsync.

## Límites

Hace falta OpenGL 3.3 y un escritorio: no hay respaldo con la CPU, ni sirve
con KMS/DRM o en el demonio. En el navegador, los juegos corren con
otra versión del plugin, en JavaScript y WebGL 2 (`karakuri/` de KintsugiWed), que
tiene que seguir a esta. Queda por hacer: sonido, mandos,
colisiones y mapas (como módulos `.pz` de `lib/` cuando se pueda).

## Licencia

Gratis para uso personal, estudio y organizaciones sin ánimo de lucro ([PolyForm Noncommercial 1.0.0](LICENSE)). Una
empresa, o cualquier uso comercial, necesita una [licencia de pago](COMMERCIAL-LICENSE.md).
