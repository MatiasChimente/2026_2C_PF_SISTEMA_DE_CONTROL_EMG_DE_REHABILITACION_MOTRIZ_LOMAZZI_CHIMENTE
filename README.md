![Logo Institucional](https://github.com/JonatanBogadoUNLZ/PPS-Jonatan-Bogado/blob/9952aac097aca83a1aadfc26679fc7ec57369d82/LOGO%20AZUL%20HORIZONTAL%20-%20fondo%20transparente.png)

# UNLZ — Facultad de Ingeniería 
## Ingeniería Mecatrónica — 








## ✅ Checklist de entrega
- [X] Naming correcto del repo: `ANIO_CUATRIMESTRE_TIPO_PROYECTO_APELLIDOS`
- [X] Título, autores, materia, **tipo (PPS/PF)**, año y cuatrimestre completos
- [X] Brief completo (one-liner + pitch + problema + solución + alcance + estado)
- [ ] Instrucciones de uso reproducibles (otro puede correrlo)
- [ ] Lista de componentes con cantidades y modelos
- [ ] Esquemáticos/planos adjuntos en `PLANOS/`
- [ ] Fotos / video demostración en `MULTIMEDIA/`
- [ ] Informe PDF en `INFORMES/` (si aplica)

---

# Sistema de control wearable mediante señales EMG para rehabilitación motriz

**Tipo:** PF  
**Año:** 2026 — **Cuatrimestre:** 2C  

**Carrera:** Ingeniería Mecatrónica  
**Materia / Curso:** Proyecto en ingeniería mecatrónica  
**Docente / Cátedra:** Ezequiel, Blanca · Cristian, Lukaszewicz · Juan Ignacio, Szombach 
**Autor/es:** LOMAZZI, Bianca — 44650286 · CHIMENTE, Matias — 44709249

---

## Introducción / Objetivo

**Contexto (2–4 líneas):**  
El proyecto se enfoca en personas que presentan limitaciones en la movilidad de las extremidades superiores. Busca introducir una solución tecnológica y accesible en los entornos de rehabilitación física para asistir tanto a pacientes como a profesionales de la salud.

**Problema a resolver:**  
La necesidad de potenciar y asistir los procesos de rehabilitación física convencionales mediante herramientas interactivas que aumenten la motivación y adherencia al tratamiento.

**Objetivo general:**  
Desarrollar un sistema integrado que combine hardware wearable, procesamiento de señales biomédicas y software interactivo para asistir la rehabilitación motriz.

**Objetivos específicos:**
- Capturar e interpretar impulsos eléctricos generados por la contracción muscular utilizando sensores EMG integrados en una manga auxética.
- Traducir las intenciones de movimiento en comandos inalámbricos para controlar un vehículo robótico.
- Proveer una plataforma web interactiva y lúdica ("Robrain Kids") que estimule al paciente y permita registrar indicadores de desempeño para el seguimiento médico.

---

## Índice
- [Brief](#brief)
- [Descripción técnica](#descripción-técnica)
- [Arquitectura del sistema](#arquitectura-del-sistema)
- [Instrucciones de uso](#instrucciones-de-uso)
- [Tecnologías utilizadas](#tecnologías-utilizadas)
- [Listado de componentes](#listado-de-componentes)
- [Esquemáticos / Planos](#esquemáticos--planos)
- [Fotos / Videos](#fotos--videos)
- [Estructura del repositorio](#estructura-del-repositorio)
- [Autor](#autor)
- [Licencia](#licencia)

---

## Brief

**Descripción del proyecto en una linea**  
Es un sistema que permite controlar un auto a distancia y juegos en una computadora o celular mediante la contracción de los músculos de los brazos, utilizando sensores incorporados en unas mangas.

**Presentación breve**  
Este proyecto **Sistema de control mediante sensores musculares que se colocan en los brazos** (tipo **PF**, **2026 2C**) resuelve **la falta de motivación y seguimiento en las terapias motrices** mediante **una manga con sensores musculares conectada a un auto y un entorno virtual.**.  
Está orientado a **personas y niños con limitaciones de movilidad en los brazos** y permite **realizar un seguimiento objetivo de la evolución terapéutica.**  
Se implementa con **microcontroladores, sensores musculares e impresión 3D** y se valida mediante **actividades interactivas y el control del vehiculo.**.

### Problema
- **Contexto:** Entornos clínicos u hogareños de rehabilitación física, especialmente aquellos que tratan a niños y niñas.
- **Dolor principal:** El sistema requiere sensores musculares costosos y específicos y baterías recargables que necesitan mantenimiento y tiempo de carga.
- **Impacto:** Robrain busca mejorar aspectos como el costo de los sensores y componentes electrónicos, el tiempo necesario para cargar las baterías y preparar el equipo, y los posibles errores de conexión o calibración. También busca garantizar mayor seguridad durante su funcionamiento y obtener mediciones musculares confiables y estables durante las sesiones de rehabilitación.

### Solución propuesta
- **Qué hace:**
- Detecta la actividad muscular de los brazos mediante sensores EMG integrados en mangas adaptables.
- Transforma las contracciones musculares en acciones dentro de juegos interactivos o en el movimiento de un vehículo robótico.
- Permite realizar ejercicios de rehabilitación de una manera más dinámica, interactiva y entretenida.
- **Cómo lo hace:** Sensor EMG → ESP32 → Transmisión inalámbrica → Hub central → Auto / Pagina Web.
- **Valor diferencial:** Su portabilidad extrema por el diseño desmontable, el bajo consumo energético y la adaptabilidad de la manga impresa en 3D.

### Alcance
**Incluye:**
- [1] Desarrollo de manga auxética ajustable con unidad de control con ESP32 C3 Super Mini y bateria LiPo.
- [2] Vehículo robótico con sensor de proximidad y carrocerías 3D.
- [3] Aplicación web "Robrain Kids" para interacción y registro de progreso.

**No incluye (por ahora):**
- [A] Certificación médica de grado clínico.

### Estado del proyecto
- **Madurez:** Prototipo
- **Qué funciona hoy:** Diseño de la manga y unidad de control, dock de carga, interfaz de usuario web "Robrain Kids", lectura en tiempo real, funcionalidad completa del vehiculo incluyendo sensor de proximidad.
- **Próximos pasos:** Obtener certificación medica.

### Demo rápida
- **Video / GIF:** [link o ruta en MULTIMEDIA]
- **Instrucciones express (2 minutos):**
  1) Verificar la carga: Asegurar que las mangas y el auto tengan bateria.
  2) Colocar las mangas: Limpiar la piel de los brazos del paciente, colocar electrodos descartables nuevos en los sensores y ajustar cada manga de forma firme sobre el musculo a trabajar.
  3) Conectar la central y la app: Enchufar la central por USB a la computadora, abrir la app web en un navegador web con el bluetooth activado y vincular Robrain-Hub.
  4) Encender los dispositivos: Encender las dos mangas mientras el paciente mantiene los brazos quietos y relajados. Si se va a utilizar el auto, encenderlo también; todos los componentes se conectan automáticamente con la central.
  5) Seleccionar paciente y calibrar: Elegir o crear el perfil del paciente y realizar la calibración rápida.
  6) Iniciar sesión: Elegir entre Mini juegos (4 opciones: Estallido de globos, Pégale al Topo, Súper Auto Adaptado o Galaxia Invasora) o auto físico.
  7) Ajustar parámetros si es necesario: Desde la pestaña ajustes, modificar la sensibilidad de cada brazo en tiempo real o recalibrar en caso de fatiga del paciente.
  8) Guardar progreso y cerrar: Revisar los resultados de fuerza y tiempo de reacción en la pestaña Evolución. Apagar las mangas y el auto, retirar los electrodos con cuidados y desenchufar la central.

---

## Descripción técnica
El sistema se compone de una unidad wearable equipada con un sensor MyoWare que capta los impulsos de contracción muscular. Esta señal ingresa a una unidad central comandada por un ESP32 C3 Super Mini, alimentado por una batería LiPo de 3.7V (600mAh). Las señales procesadas son enviadas inalámbricamente para comandar tanto las acciones de un vehículo robótico (equipado con parada de emergencia por proximidad) como los eventos dentro del software web "Robrain Kids". El hardware se integra a la piel del usuario a través de una manga con geometría auxética impresa en 3D.

---

## Arquitectura del sistema

**Entradas:**
- Sensor Electromiográfico (MyoWare)
- Sensor de proximidad (para detección de obstáculos)

**Procesamiento / Control:**
- Microcontrolador ESP32 C3 Super Mini
- Plataforma web para el registro de indicadores de desempeño
- Hub central manejado por ESP32 C3 Super Mini

**Salidas:**
- Sistema de actuación del vehículo robótico (motores)
- Funcionamiento de juegos interactivos en tiempo real

**Interfaz:**
- Aplicación web "Robrain Kids" (dashboard interactivo de rehabilitación)


---

## Instrucciones de uso

### Requisitos previos
- [Software / IDE]
- [Drivers / librerías]
- [Hardware mínimo]

### Instalación / Puesta en marcha
1) [Clonar / descargar]
2) [Instalar dependencias]
3) [Cargar firmware / ejecutar]
4) [Validar funcionamiento]

### Uso
- **Modo normal:** [cómo se usa]
- **Calibración (si aplica):** [pasos]
- **Notas:** [cuidados, recomendaciones]

---

## Tecnologías utilizadas
- **Robótica / Control:** ESP32 C3 Super Mini, ESP32
- **Electrónica:** Sensor MyoWare 2.0, Batería LiPo 3.7V 600mAh, Sensores de proximidad HRC SR04.
- **Programación:** C, Python.
- **Plataformas / Tools:** Netlify 
- **IA:** Claude, Gemini

---

## Listado de componentes

| Componente | Cantidad | Modelo / Especificación | Función |
|---|---:|---|---|
| Sensor EMG | [2] | [Modelo] | [Función] |
| Microcontrolador | [2] | ESP 32 C3 Super Mini | [Función] |
| Microcontrolador | [1] | ESP 32 | [Función] |
| Bateria | [2] | LiPo 3.7 V 600 mAh | [Función] |
| Soporte wearable | [2] | Manga auxética 3D | [Función] |

---

## Esquemáticos / Planos
- Esquematico auto
  ![Plano electrónico auto](Planos/Electronicos/Auto/Proyectofinalconexionauto.jpg)
- Esquematico manga
  ![Plano electrónico manga](Planos/Electronicos/Manga/proyectofinalconexionesmanga.jpg)

---

## Fotos / Videos
- Foto 1 → `MULTIMEDIA/[archivo]`
- Foto 2 → `MULTIMEDIA/[archivo]`
- Video demo → `MULTIMEDIA/[archivo]` o [link]

---

## Autor
**[LOMAZZI, Bianca]** — [44650286]  
**[CHIMENTE, Matias]** — [44709249]  
Contacto: [biancalujan58@gmail.com / [LinkedIn](https://www.linkedin.com/in/biancalomazzi/)]

Contacto: [matias.chimente@gmail.com / [LinkedIn](https://www.linkedin.com/in/matias-chimente/)]

---

## Licencia
[Definir según la cátedra: MIT / uso académico / etc.]

---

## About 
El presente proyecto consiste en el diseño y desarrollo de un sistema integrado orientado a la rehabilitación motriz de personas con limitaciones en la movilidad de las extremidades superiores.

**PF — SISTEMA DE CONTROL EMG DE REHABILITACION MOTRIZ — FI-UNLZ — 2026 2C — Lomazzi, Chimente**
