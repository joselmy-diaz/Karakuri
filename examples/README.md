# Ejemplos de Karakuri

Juegos 2D; se ejecutan con `kintsugictl` desde la carpeta de Karakuri.

| Ejemplo | Qué muestra |
|---|---|
| `breakout.pz` | Un juego completo: pala, bola, ladrillos, vidas y carteles hechos con Trama. |
| `worm.pz` | Una arena donde ocho familias de gusanos compiten por la comida: cada bolita da la vida que tiene, el tablero no tiene bordes (se sale por un lado y se entra por el otro), con la energía a cero mueren de hambre y al llenarla tienen cuatro hijos (dos iguales y dos distintos, de otro color y con la red algo cambiada), que les alargan la barra de vida; la última familia sigue mientras aguante, o con un límite de tiempo gana la que va mejor. Los mueven redes neuronales escritas en Kintsugi (`worm/`) que aprenden a la vista, con una partida de entrenamiento en cada núcleo (`parallel`; "Learn" dice cuántos); puedes entrar a jugar contra ellas, pausar, ampliar un sector con la rueda y seguir a un gusano, ver cuánto pesa cada conexión, cambiar el código de cada neurona con un clic y guardar y abrir redes ONNX eligiendo carpeta, archivo y familia. |
| `swarm.pz` | Miles de sprites a la vez y cuánto tarda cada frame (`-- 10000 vsync`: cuántos y al ritmo del monitor). |

```sh
kintsugictl examples/breakout.pz
```
