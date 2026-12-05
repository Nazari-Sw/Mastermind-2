# Mastermind 2 — Nazari Software

Procesador de mastering modular en formato VST3. Es un plugin aparte de Mastermind 1: tiene otro ID, así que los dos pueden estar instalados a la vez.

## Cadena

Los módulos se procesan en el orden de la barra **Cadena**. Para cambiar el orden, arrastra un módulo; el punto de color lo activa o lo pone en bypass.

| Módulo | Qué hace | Controles |
|---|---|---|
| **EQ** | 6 bandas (low shelf, 4 campanas, high shelf) más un low cut. Cada banda puede trabajar en estéreo, Mid o Side | Frecuencia, Ganancia, Q, Low cut. Los puntos se arrastran en la pantalla y la rueda del mouse cambia la Q |
| **Dynamics** | Compresor de 3 bandas con cruces Linkwitz-Riley | Cruces, umbral por banda, Ratio, Ataque, Release, Mix |
| **Exciter** | Armónicos por banda (cortes en 200 Hz y 4 kHz), en modo Tape, Tube o Warm | Graves, Medios, Agudos, Mix |
| **Imager** | Ancho estéreo por banda (0–200 %) | Ancho de cada banda y los dos cruces |
| **Low End** | Pasa a mono lo que está bajo la frecuencia elegida, shelf de sub y Punch (realce de transientes en los graves) | Mono bajo, Peso del sub, Frec. sub, Punch |
| **Clipper** | Recorte suave antes del limitador | Drive, Techo, Suavidad |
| **Maximizer** | Limitador con lookahead de 5 ms y release adaptativo. Transparente: el más limpio; Punch: deja pasar más ataque; Club: suma hasta 1 dB de recorte suave para un sonido más denso | Threshold, Ceiling, Carácter (release), Transientes, Link estéreo |

**Medición:** LUFS integrado, short-term y LRA según ITU-R BS.1770-4 / EBU R128, además de true peak, correlación y niveles. Para reiniciar el integrado, haz clic en el número grande. El objetivo puede ser **Club** (−8 LUFS) o **Streaming** (−14 LUFS).

**Asistente:** escucha 8 segundos de la canción mientras suena y ajusta el Threshold del Maximizer para llegar al objetivo elegido. Si falta, puedes volver a usarlo.

**Otras funciones:**
- Presets.
- Comparación A/B.
- Deshacer.
- Bypass con *Igualar volumen*, para comparar a igual loudness.
- Delta, para escuchar solo lo que cambia.
- Oversampling de 1×, 2× o 4× sobre toda la cadena.
- En Ajustes: tamaño de la interfaz (80–150 %) y color de acento.

**Latencia:** el plugin informa su latencia al DAW, así que FL Studio la compensa sola. Es de 5 ms más el retardo del oversampling.

## Compilar en Windows

Necesitas:
- **Visual Studio 2022** con la carga de trabajo *Desarrollo para el escritorio con C++*. Esta incluye CMake.
- **Git**.

Lo más simple es hacer doble clic en `compilar.bat`. Si prefieres hacerlo a mano, desde *Developer PowerShell for VS*, en la carpeta del proyecto:

```powershell
cmake -B build -A x64
cmake --build build --config Release
```

La primera vez CMake descarga JUCE 8.0.4 por sí mismo, así que hace falta internet. Si ya tienes JUCE, puedes usar tu copia con `-DMASTERMIND_JUCE_DIR=C:/ruta/a/JUCE`.

El plugin queda en:

```
build\Mastermind2_artefacts\Release\VST3\Mastermind 2.vst3
```

Copia esa carpeta completa a `C:\Program Files\Common Files\VST3\`. Después, en FL Studio, abre *Options → Manage plugins → Find plugins*.

## GitHub Actions

`.github/workflows/build.yml` compila Windows, macOS (binario universal) y Linux en cada push. Los `.vst3` quedan en la pestaña *Actions*, como artefactos.

## Pruebas offline (opcional)

```bash
cmake -B build-test -DMASTERMIND_BUILD_TESTS=ON
cmake --build build-test --config Release
```

`Mastermind2Test` revisa varias cosas:
- Que el medidor dé −20 LUFS con un tono de 1 kHz a −20 dBFS.
- Que la latencia informada sea la real con 1×, 2× y 4×.
- Que ningún preset pase el techo.
- Que no aparezcan NaN con silencio, ruido o denormales.
- Que Delta se anule con la cadena vacía.

Si le pasas una ruta como argumento, también guarda capturas de la interfaz.

## Créditos

- Fuentes de la interfaz: Inter y JetBrains Mono, con licencia SIL OFL; las licencias están en `Resources/fonts`.
- El título usa la misma imagen en Dekatron Italic que los demás plugins de Nazari Software.

© 2026 Nazari Software
