# Ejemplos de Karakuri

Juegos 2D; se ejecutan con `kintsugictl` desde la carpeta de Karakuri.

| Ejemplo | Qué muestra |
|---|---|
| `breakout.pz` | Un juego completo: pala, bola, ladrillos, vidas y carteles hechos con Trama. |
| `worm.pz` | Una arena donde ocho familias de gusanos compiten por la comida: cada bolita da la vida que tiene, el tablero no tiene bordes (se sale por un lado y se entra por el otro), la energía baja más despacio cerca de alguien de su familia y más deprisa cerca de un rival (se elige cuánto y a qué distancia), con la energía a cero mueren de hambre y al llenarla tienen cuatro hijos, que les alargan la barra de vida (si hay una familia sin nadie, uno es para ella, con la red algo cambiada, y la familia vuelve); "Food" dice cuántas bolitas hay a la vez, para que la comida escasee; la primera familia que se queda sola gana y sigue mientras aguante, o con un límite de tiempo gana la que va mejor. Los mueven redes neuronales escritas en Kintsugi (`worm/`) que aprenden a la vista, con una partida de entrenamiento en cada núcleo (`parallel`); los controles van en una pestaña que flota sobre el tablero (se arrastra por su barra y un clic en ella, o H, la pliega); puedes pausar, ampliar un sector con la rueda y seguir a un gusano. Las redes se ven, se cambian y se guardan desde partinIde mientras juegan (Neural Networks, Ctrl+Shift+U): la que se elige allí es la familia que se sigue en el juego, y la cambiada se queda en su familia en las partidas siguientes; "All equal" la da a todas. Al empezar, sigue desde las guardadas en `networks/` (`net-1.onnx` a `net-8.onnx` o `winner.onnx`) |
| `particles.pz` | Nubes de miles de partículas que giran, se arrastran y chocan con chispas. Dibuja las que el equipo puede mover con fluidez. |
| `swarm.pz` | Miles de sprites a la vez y cuánto tarda cada frame (`-- 10000 vsync`: cuántos y al ritmo del monitor). |

```sh
kintsugictl examples/breakout.pz
```

En el navegador, desde la carpeta de KintsugiWed, con su servidor instalado (cada juego, en su dirección:
`http://127.0.0.1:8090/particles`):

```sh
kintsugictl web ../Karakuri/examples --open
```

`worm.pz` corre también en el navegador. Las redes guardadas están en este equipo: las lee
un módulo, `worm_networks.pz`, que solo ve `networks/` y hay que aceptar una vez:

```sh
kintsugictl module allow ../Karakuri/examples/worm_networks.pz
kintsugictl web ../Karakuri/examples/worm.pz --open
```
