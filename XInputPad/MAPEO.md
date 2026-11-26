# Mapeo objetivo del mando (distribución original de PS2)

| PS2        | Xbox      | Acción                                                   |
|------------|-----------|----------------------------------------------------------|
| Stick izq. | Stick izq.| Moverse (analógico)                                      |
| Stick der. | Stick der.| Cámara                                                   |
| X          | A         | Usar objeto                                              |
| Círculo    | B         | Cambiar de postura                                       |
| Cuadrado   | X         | Vaciar pulmón (aguantar respiración) / tomar-usar objetos|
| Triángulo  | Y         | Acción / bajar arma                                      |
| L1         | LB        | Fijar objetivo (autoapuntado de consola)                 |
| R1         | RB        | Disparar                                                 |
| L2         | LT        | Prismáticos                                              |
| R2         | RT        | Mira de francotirador                                    |
| L3         | L3        | (sin asignar)                                            |
| R3         | R3        | Recargar                                                 |
| Cruceta ←/→| Cruceta ←/→| Objeto de inventario anterior / siguiente               |
| Cruceta ↑/↓| Cruceta ↑/↓| Arma siguiente / anterior (en PC: zoom +/-, ver nota)    |
| Start      | Start     | Menú de pausa                                            |
| Select     | Back      | Mapa e información                                       |

## Estado: v0.4.2 — jugable, confirmado por el usuario (2026-11-26)

Teclas de PC que envía el plugin:

| Mando | Normal | En mira / prismáticos |
|---|---|---|
| A (Cruz) | X — usar objeto | |
| B (Círculo) | Z — cambio de postura | |
| X (Cuadrado) | G — tomar/soltar objeto | F — vaciar pulmón |
| Y (Triángulo) | E + C — acción + bajar arma | |
| LB (L1) | Q — fijar objetivo | |
| RB (R1) | clic izquierdo — disparar | |
| LT (L2) | B — prismáticos (activa/desactiva) | |
| RT (R2) | Espacio — mira (activa/desactiva) | |
| R3 | R — recargar | |
| L3 | (libre) | |
| Cruceta ↑ / ↓ | `.` / `,` — arma siguiente / anterior | rueda — zoom + / − (cada 20 ms) |
| Cruceta ← / → | inventario: abre (tecla Inventory) y navega `,` / `.`; se cierra solo a los 1,5 s | |
| Back (Select) | Tab — mapa | |
| Start | Esc — pausa | |
| Stick izq. | W A S D (poco inclinado = Shift, caminar) | |
| Stick der. | ratón (cámara) | |

Notas:
- La mira y los prismáticos se activan con un toque; el plugin recuerda el modo (Start/Back lo reinician).
- La tecla de inventario es un interruptor; se configura con `InventoryKey` (por defecto `I`).
- El joystick nativo del juego se le entrega en reposo (`NativeJoystick=0`) para evitar entradas dobles.

## Siguiente fase (pendiente)
Versión nativa tipo GInput: movimiento analógico real a través de la capa de entrada del motor,
vibración y, si es posible, iconos de botones de consola.
