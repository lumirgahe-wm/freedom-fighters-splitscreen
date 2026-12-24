# Guía: Freedom Fighters a pantalla dividida (mod no oficial)

## Lo que necesitas

- Freedom Fighters de **Steam**, instalado. Otras versiones no funcionan (el instalador lo comprueba y no toca nada).
- Windows 10 u 11.
- Para dos jugadores: un mando y teclado con ratón, o dos mandos (mandos Xbox o mandos USB).

## Instalar

1. Descarga `FreedomFighters-SplitScreen-Setup.exe` desde la página **Releases** de este repositorio.
   Comprueba, si quieres, que su SHA-256 coincide con el que aparece en esa página.
2. Ábrelo. El programa no está firmado, así que Windows puede decir **«Windows protegió tu PC»**:
   pulsa **«Más información»** y después **«Ejecutar de todas formas»**.
3. Elige el **idioma** (español o inglés). Es el idioma de los textos del mod dentro del juego.
4. El instalador busca el juego en Steam. Si no lo encuentra, pulsa **Examinar** y elige la carpeta del juego.
5. Elige cómo instalarlo:
   - **Instalar en el juego de Steam**: juegas con el botón Jugar de Steam. Si Steam verifica los archivos, quita el mod;
     abre otra vez el instalador para volver a ponerlo.
   - **Hacer una copia aparte** (unos 640 MB): el juego de Steam se queda como está. Puedes crear un acceso directo
     en el escritorio y añadir la copia a tu biblioteca de Steam (Steam tiene que estar cerrado para eso).
6. Si quieres, marca **Copiar mis partidas normales al mod** (tus partidas normales no se cambian).
7. Elige la **bandera** que sustituye a la de Estados Unidos: Colombia, Argentina, España, México o Perú
   (o déjala como en el juego).
8. Pulsa **Instalar**.

Para **actualizar** o **reparar**, abre el instalador nuevo y pulsa **Actualizar o reparar**.
Para **desinstalar**, abre el instalador y pulsa **Desinstalar**; te pregunta si quieres conservar las partidas de 2 jugadores.

## Jugar

1. Abre el juego (botón Jugar de Steam, o el acceso directo de la copia).
2. En el menú principal elige **2 JUGADORES**.
3. En esa página:
   - **JUGADOR 1** y **JUGADOR 2**: pulsa para cambiar quién usa el teclado y ratón y quién cada mando.
   - **IDIOMA**: cambia los textos del mod entre español e inglés.
   - **CONTINUAR**: sigue a los perfiles. Crea uno nuevo (**NEW**) o carga uno (**LOAD**).
4. La campaña se juega entera con los dos héroes, cada uno en su mitad de la pantalla.

### En la partida

- **Caído:** si un jugador cae, el otro puede reanimarlo acercándose a él y pulsando la tecla de acción.
  Cuesta un botiquín. Si no tiene, aparece «NECESITAS UN BOTIQUÍN». Hay un tiempo límite, que se ve en pantalla.
- **Espectador:** si un compañero se pierde hasta el siguiente nivel, puedes mirar a un aliado o mover una cámara libre
  (ESPACIO en teclado, R1 en mando, para pasar al siguiente).
- **Menú de pausa → OPCIONES DE 2 JUGADORES:**
  - **FUEGO AMIGO**: si los jugadores se pueden herir entre sí.
  - **ZOOM EN AMETRALLADORA**: si al subirte a una ametralladora fija mantienes el aumento que tenías con los prismáticos
    o el rifle de francotirador.
  - El aspecto de cada jugador.

## Problemas conocidos

- Solo funciona con la versión de Steam.
- Con dos pantallas el juego a veces se cierraba al dibujar; el mod ahora salta la pieza dañada, pero la causa no se conoce.
  Si se cierra, el mod guarda un informe en la carpeta `crash` del juego.
- El texto «VIEW MAP» solo sale en la mitad del jugador 1.
- La bandera izada al final de las misiones también se cambia, pero no se ha visto en el juego.
- En pantalla completa el juego original gasta un núcleo del procesador esperando; el mod lo reduce.
- El registro del mod está en `splitscreen.log`, en la carpeta del juego. Mándalo si informas de un problema.
