# Drops · Plan de implementación en Blood

Drops permite elegir un volumen montado en Linux, consultar su capacidad y entrar en carpetas hasta identificar los archivos que ocupan espacio. También permite gestionar archivos y limpiar elementos de la caché del usuario.

## Estado de implementación

`main.blood` contiene la interfaz y la gestión de acciones. `theme.blood` define la paleta Blood y lee el tema activo de Omarchy. `storage.blood` mantiene los datos de montajes, agrupa capacidades y procesa el recorrido por lotes. `native_scan.c` proporciona las operaciones de Linux, incluido el recorrido con descriptores de directorio y la limpieza limitada a la caché. El [README](README.md) describe el uso y las restricciones actuales.

Las etapas siguientes conservan los objetivos del plan. Quedan pendientes el inventario de montajes virtuales y de red, el trabajo en segundo plano, los errores detallados por ruta, la búsqueda en todo un volumen y la distribución portátil. El análisis actual es cooperativo y cancelable entre lotes.

Blood está en prealfa. Su [repositorio oficial](https://github.com/anomalyco/blood) documenta la creación de proyectos, los efectos de sistema, las tareas concurrentes, la UI nativa y los requisitos gráficos de Linux. La [guía del sitio](https://blood-lang.org/) muestra cómo sustituir el sistema de archivos en pruebas. Las firmas concretas se verificarán contra la versión fijada para Drops.

## Cómo interpretar el espacio

| Pregunta | Dato que mostrará Drops |
| --- | --- |
| ¿Dónde está esta carpeta? | Volumen, dispositivo de respaldo cuando se conozca y ruta de montaje. Un disco puede contener varios volúmenes y varios montajes pueden compartir capacidad. |
| ¿Cuánto puedo guardar aquí? | Capacidad, uso y espacio disponible para el usuario en el sistema de archivos de esa ruta. Indicar reservas y cuotas conocidas por separado. |
| ¿Qué ocupa esta carpeta? | Bytes asignados al directorio y su contenido, tamaño lógico y porcentaje de la capacidad del volumen. En el desglose de hijos, indicar también el porcentaje de la carpeta. |
| ¿Cuánto espacio queda por explicar? | Diferencia entre el uso informado por el sistema y los bloques contabilizados. Mostrar la cobertura y los errores. Nunca presentar esa diferencia como espacio que se pueda borrar. |

Guardar bytes enteros y formatear las unidades al dibujar. Ordenar por bytes. Si un total es cero o desconocido, omitir el porcentaje. No sumar un directorio y sus descendientes en el mismo desglose.

Por ejemplo, si Descargas ocupa 30 GiB en un volumen de 500 GiB con 80 GiB disponibles, la vista mostrará 6 % del volumen y 80 GiB disponibles en él. Al entrar en una unidad externa montada dentro de Descargas cambiará el resumen. Su contenido quedará fuera de los 30 GiB.

## Etapas y criterios de aceptación

### 1. Obtener una base compilable

- Crear un proyecto temporal con `blood new`, comparar el manifiesto y el punto de entrada con la maqueta, adaptar Drops y registrar la versión exacta del compilador y los paquetes.
- Compilar un ejemplo oficial de `ui` y abrir una ventana en el escritorio. Revisar Clang, Vulkan, wgpu-native y las bibliotecas de ventanas y fuentes que pida esa versión. Si falla el entorno gráfico, continuar con el análisis desde un ejecutable de consola en Blood.
- Inventariar las operaciones disponibles en la biblioteca estándar. Comprobar listado, metadatos sin seguir enlaces, identidad de archivos, bloques asignados, volúmenes, cancelación, renombrado sin reemplazo y papelera. Documentar qué necesita integración con Linux.

**Se completa cuando** el proyecto pasa `blood check`, se puede ejecutar con `blood run` y existe una lectura real de una carpeta de prueba. La ventana debe abrir antes de integrar la interfaz del paso 4.

### 2. Identificar los volúmenes y medir su capacidad

- Separar la consulta al sistema de la lógica en Blood. Usar servicios sustituibles para obtener montajes, consultar capacidad y leer metadatos. Para operaciones ausentes en Blood, aislar la integración con Linux en un adaptador pequeño.
- Evaluar `/proc/self/mountinfo` para identificar montajes y `statvfs` para capacidad. Distinguir bloques libres de los disponibles al usuario. Detectar montajes repetidos, de solo lectura y unidades extraíbles. Evitar sumar capacidad compartida.
- Mostrar todos los montajes en el explorador. Identificar los sistemas virtuales y permitir abrirlos sin incluirlos en los totales del almacenamiento físico. Iniciar el análisis de montajes de red bajo demanda.

**Se completa cuando** los datos de cada volumen coinciden con las consultas de referencia de Linux en bytes, dentro de las variaciones durante la lectura. Al desconectar una unidad se invalida su análisis y se bloquean las acciones pendientes sobre ella.

### 3. Construir el escáner en Blood

- Partir del [contrato de std.sys.Fs](https://github.com/anomalyco/blood/blob/dev/std/sys/fs.blood). Usar `list_lossless` para detectar nombres que no se puedan representar en UTF-8 y `lstat` para distinguir enlaces. Conservar la identidad original de cada ruta. Desactivar las acciones si solo se dispone de un nombre aproximado.
- Recorrer con una pila explícita, incluir archivos ocultos y acumular desde las hojas hacia la raíz. Leer metadatos sin abrir el contenido. Mostrar enlaces simbólicos sin seguirlos durante el cálculo. Detener cada rama al cambiar de montaje y ofrecer acceso al otro montaje.
- Contar una sola vez cada archivo con enlaces duros por dispositivo e inodo en el análisis del volumen. Mostrar todas las rutas y marcar las compartidas. Atribuir los bloques a la primera ruta en orden estable y explicar esa regla en el detalle. No prometer que borrar esa ruta liberará esos bloques.
- Distinguir tamaño lógico y bloques asignados en archivos dispersos. Si solo hay tamaño lógico, etiquetarlo como tal. Las instantáneas, la compresión y los bloques compartidos pueden impedir una atribución física exacta.
- Ejecutar el recorrido en segundo plano con las tareas de Blood. Enviar lotes con identificador de análisis, totales parciales, entradas procesadas y errores por ruta. Cancelar al cambiar de volumen y descartar mensajes antiguos. Limitar las tareas simultáneas y conservar en memoria los agregados y las filas necesarias para navegar.

**Se completa cuando** un árbol controlado con subcarpetas, archivos ocultos, enlaces, archivos dispersos y una carpeta sin permisos produce totales verificables. Comparar con `du -x -B1` en un árbol sin montajes anidados ni enlaces compartidos y verificar esos casos aparte. Una ruta inaccesible marca sus antecesores como parciales y permite continuar.

### 4. Conectar el explorador nativo

- Sustituir las cifras de muestra por un selector de volúmenes, barra de uso, ruta navegable y tabla de hijos ordenada por espacio ocupado. Mostrar nombre, tipo, tamaño, porcentaje, fecha y estado de lectura. Permitir entrar, subir y abrir una ruta directamente.
- Conectar Analizar, Cancelar y Actualizar. Diferenciar una carpeta vacía de una pendiente o inaccesible. Permitir consultar los errores y reintentar. Mantener la navegación disponible mientras se calculan los totales.
- Buscar por nombre o ruta en el volumen analizado, indicar si quedan resultados pendientes y permitir ordenar y filtrar por tipo. Paginar las filas grandes. Mantener foco visible, navegación por teclado y etiquetas en inglés.

**Primer entregable de uso diario.** Desde un volumen se puede localizar un archivo grande, consultar el peso de sus carpetas superiores, volver al resumen y repetir la medición sin reiniciar Drops.

### 5. Administrar archivos y carpetas

1. Abrir archivos con la aplicación del sistema y ofrecer edición mediante un editor externo. Al regresar, actualizar metadatos y totales. Proponer un editor integrado solo si se necesita editar contenido dentro de Drops.
2. Renombrar dentro de la misma carpeta. Validar el nombre, rechazar separadores y destinos existentes, y usar una operación que impida sobrescrituras incluso si hay cambios concurrentes.
3. Mostrar la ruta completa, el tipo y el tamaño conocido antes de eliminar. Proponer la papelera del escritorio como acción predeterminada. Si no está disponible, informar y ofrecer el borrado definitivo como acción separada con confirmación explícita. Distinguir el enlace de su destino. Proteger la raíz y los puntos de montaje y evitar cruzarlos al borrar un árbol.
4. Revalidar identidad, montaje y permisos al ejecutar. Si el objeto cambió, detener la acción. Mostrar el estado pendiente, reconciliar con el resultado y releer las ramas afectadas ante fallos parciales. Volver a consultar el espacio disponible, ya que mover a la papelera puede conservar los bloques en el mismo volumen.

**Se completa cuando** se comprueban en una carpeta desechable la cancelación, las colisiones, los permisos denegados, el reemplazo de una ruta por un enlace, la edición externa y la eliminación de una carpeta con contenido. Los errores deben identificar la ruta y conservar la navegación.

### 6. Validar y distribuir localmente

- Usar `blood test` con `std.sys.MemFs` y servicios simulados para los casos que necesiten datos de volúmenes. Cubrir agregación, porcentajes, orden, cancelación y resultados tardíos. Comprobar permisos, enlaces, papelera y montajes en Linux con datos temporales.
- Medir tiempo hasta el primer resultado, duración total, memoria máxima y respuesta al cancelar en árboles pequeños, profundos y con muchos archivos. Ajustar el tamaño de los lotes según estas mediciones.
- Ejecutar comprobación de tipos, lint, pruebas y compilación con la versión fijada. Abrir el binario desde una sesión de escritorio y documentar en el README los requisitos y comandos que funcionaron.

**Cierre.** La aplicación funciona con los permisos del usuario, describe cualquier cobertura parcial y refleja los cambios reales en el explorador y en el resumen del volumen.
