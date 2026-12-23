# Mapeo del mando (distribución de PS2)

| PS2 | Xbox | Jugando | En la mira / prismáticos |
|---|---|---|---|
| Stick izq. | Stick izq. | Moverse (poco inclinado: caminar) | |
| Stick der. | Stick der. | Cámara | Apuntar |
| Cruz | A | Usar / elegir objeto | |
| Círculo | B | Cambiar de postura | |
| Cuadrado | X | Tomar / soltar objeto | Vaciar pulmón |
| Triángulo | Y | Acción / bajar arma; con una granada en la mano, segundo lanzamiento | |
| L1 | LB | Fijar objetivo | |
| R1 | RB | Disparar; con una granada, primer lanzamiento | Disparar |
| L2 | LT | Prismáticos | |
| R2 | RT | Mira de francotirador | |
| R3 | R3 | Recargar | |
| Cruceta ←/→ | Cruceta ←/→ | Ruleta de objetos: abrir y pasar | Inclinarse |
| Cruceta ↑/↓ | Cruceta ↑/↓ | Arma siguiente / anterior; cierra la ruleta o guarda el objeto | Zoom |
| Start | Start | Pausa | |
| Select | Back | Mapa e información | |

L3 no tiene acción en un jugador. En coop, los botones del jugador 2 se cambian en `[Jugador2]` de `SniperElite.Coop.ini`.

## Menús

| Botón | Menús | Mapa | Briefing | Cinemáticas |
|---|---|---|---|---|
| Cruceta / stick izq. | Moverse | ←/→ pestaña, ↑/↓ texto, stick mueve el mapa | ←/→ pestaña, ↑/↓ texto | |
| Cruz / A | Aceptar | | Continuar | |
| Círculo / B | Volver | Cerrar | | |
| Start | | | Continuar | Saltar |
| L2 / R2 | | Alejar / acercar | | |
| L3 / R3 | | Centrar en el objetivo / en el jugador | | |

Los controles del mapa son los del jugador 2 en coop.

## Ruleta de objetos
- ←/→ la abren y pasan de objeto; Cruz elige y deja el objeto en la mano.
- ↑/↓ la cierran, o guardan el objeto y vuelven al arma.
- Se cierra sola a los 2,5 s sin tocarla (`RuletaMs`). El objeto que ya tienes en la mano no se quita nunca por tiempo.
- Con la bomba de tiempo en la mano, ←/→ cambian los segundos.

## Teclas que simula en un jugador
Se configuran en `[Buttons]` y `[ButtonsModifier]` de `SniperElite.XInputPad.ini`. Tienen que coincidir con tus controles del juego; vienen las teclas por defecto de PC. Si cambiaste la tecla de inventario, ponla en `InventoryKey`.
