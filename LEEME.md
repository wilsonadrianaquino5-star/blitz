# Practice Tracker - como convertirlo en un mod (sin instalar nada)

Este proyecto esta completo. Solo falta "compilarlo", y GitHub lo hace gratis por ti.

## Paso a paso

1. Crea una cuenta gratis en https://github.com (si no tienes).
2. Pulsa el boton **+** arriba a la derecha -> **New repository**. Ponle un nombre (por ejemplo `practice-tracker`), dejalo en **Public** y pulsa **Create repository**.
3. En la pagina del repositorio pulsa el enlace **uploading an existing file**.
4. Abre la carpeta `RunTracker` de este zip, selecciona TODO su contenido
   (incluida la carpeta `.github`, la carpeta `src` y los archivos sueltos)
   y arrastralo a la pagina. Espera a que termine de subir y pulsa **Commit changes**.
5. Entra en la pestana **Actions**. Veras que empieza a compilar solo (tarda 5-15 minutos).
   Si te pide permiso para activar los workflows, aceptalo.
6. Cuando salga una marca verde, abre esa ejecucion y baja hasta **Artifacts**.
   Descarga **Build Output**: dentro esta el archivo `.geode`.
7. Copia el archivo `.geode` a la carpeta `geode/mods` de tu Geometry Dash
   (o instalalo desde el menu de mods de Geode, en "instalar desde archivo").

## Si sale una cruz roja

Abre la ejecucion fallida, copia el texto del error y mandaselo a Claude: lo corrige y te devuelve los archivos arreglados.

## Cosas que puedes cambiar

- `mod.json` -> `id` y `developer`: pon tu nombre de usuario (todo en minusculas en el id).
- `mod.json` -> `gd`: tiene que coincidir con la version de tu Geometry Dash (ahora 2.2091).

## Como se usa en el juego

Juega tu nivel con startpos. El mod registra solo cada run. En el menu de pausa (abajo a la izquierda):
Stats, Grafico, Exportar, Importar y Borrar (pulsar dos veces). Los ajustes estan en la pagina del mod en Geode.
