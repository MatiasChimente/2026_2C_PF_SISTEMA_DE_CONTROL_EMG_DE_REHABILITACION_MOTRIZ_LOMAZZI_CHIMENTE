![Logo Institucional](https://github.com/JonatanBogadoUNLZ/PPS-Jonatan-Bogado/blob/9952aac097aca83a1aadfc26679fc7ec57369d82/LOGO%20AZUL%20HORIZONTAL%20-%20fondo%20transparente.png)

# UNLZ — Facultad de Ingeniería 
## Ingeniería Mecatrónica

# Sistema de control wearable mediante señales EMG para rehabilitación motriz

**Tipo:** PF  
**Año:** 2026 — **Cuatrimestre:** 2C  

**Carrera:** Ingeniería Mecatrónica  

**Materia / Curso:** Proyecto en ingeniería mecatrónica 

**Docente / Cátedra:** Ezequiel, Blanca · Cristian, Lukaszewicz · Juan Ignacio, Szombach 

**Autor/es:** LOMAZZI, Bianca — 44650286 · CHIMENTE, Matias — 44709249

---

## Introducción / Objetivo

**Contexto:**  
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
- [Autor](#autor)
- [Licencia](#licencia)

---

## Brief

**Descripción del proyecto en una linea**  
Es un sistema que permite controlar un auto a distancia y juegos en una computadora o celular mediante la contracción de los músculos de los brazos, utilizando sensores incorporados en unas mangas.

**Presentación breve**  
Este proyecto **Sistema de control mediante sensores musculares que se colocan en los brazos** (tipo **PF**, **2026 2C**) resuelve **la falta de motivación y seguimiento en las terapias motrices** mediante **una manga con sensores musculares conectada a un auto y un entorno virtual.**.  
Está orientado a **personas y niños con limitaciones de movilidad en los brazos** y permite **realizar un seguimiento objetivo de la evolución terapéutica.**  
Se implementa con **microcontroladores, sensores musculares e impresión 3D** y se valida mediante **actividades interactivas y el control del vehiculo.**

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
- **Video** 

https://github.com/user-attachments/assets/90dc75c1-7f5f-42b8-928d-33bbc14400c0


- **Instrucciones express:**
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
- **Software / Navegador:** Google Chrome (en PC o Android) o Bluefy (en iOS) con soporte para Web Bluetooth API para ejecutar la aplicación web (alojada en Netlify bajo HTTPS, sin instalación). Para compilar o modificar el firmware: PlatformIO (VS Code) o Arduino IDE.
- **Drivers / Librerías:** Bluetooth activado en el dispositivo del terapeuta. Para flashear placas: drivers USB-Serie correspondientes y soporte de placas ESP32 de Espressif (incluye librerías nativas de ESP-NOW y BLE).
- **Hardware mínimo:** 2 mangas wearables (ESP32-C3 SuperMini + MyoWare 2.0 + batería LiPo 3,7 V 500 mAh + electrodos descartables Ag/AgCl), 1 Nodo Central (ESP32-C3 SuperMini conectado por USB) y una PC o celular con Bluetooth. *Opcional:* Vehículo robótico RC (ESP32 NodeMCU-32S + L298N + HC-SR04 + batería LiPo 2S 7,4 V).

### Instalación / Puesta en marcha
1) **Clonar / descargar:** Clonar este repositorio (`git clone <https://github.com/MatiasChimente/2026_2C_PF_SISTEMA_DE_CONTROL_EMG_DE_REHABILITACION_MOTRIZ_LOMAZZI_CHIMENTE.git>`) para acceder al código fuente del firmware y de la aplicación web, o ingresar directamente al enlace de la app desplegada en Netlify.
2) **Instalar dependencias:** Si se va a cargar el firmware desde cero, configurar el entorno para placas `ESP32-C3` y `ESP32 DevKit/NodeMCU-32S`. La aplicación web no requiere instalación de dependencias locales.
3) **Cargar firmware / ejecutar:** Cargar el firmware correspondiente en cada nodo (Manga Izquierda, Manga Derecha, Nodo Central y Vehículo RC). Luego, enchufar el Nodo Central por USB, abrir la app en Chrome/Bluefy con el Bluetooth activo, pulsar **Conectar** y vincular `Robrain-Hub`. Encender ambas mangas (con los brazos del paciente relajados) y, si se va a utilizar, encender el vehículo.
4) **Validar funcionamiento:** Verificar los LEDs azules de estado (luz fija en cada manga indica enlace activo; luz fija en el Nodo Central indica recepción de ambos brazos) y confirmar en pantalla que los nodos aparecen conectados. Para pruebas sin hardware físico, utilizar el botón **Probar en modo simulador**.

### Uso
- **Modo normal:** Seleccionar o crear un perfil de paciente en la app y elegir la modalidad:
  - *Mini Juegos de Rehabilitación:* 4 juegos interactivos (*Estallido de Globos*, *Pegale al Topo*, *Súper Auto Adaptado* y *Galaxia Invasora*) con 3 niveles de velocidad (Tortuga, Gato y Guepardo).
  - *Modo Auto RC:* Apretar ambos brazos para avanzar, solo izquierdo o derecho para girar, y relajar para frenar. Cuenta con frenado y retroceso automático ante obstáculos a menos de 20 cm.
  - Al finalizar, consultar métricas y gráficos en la pestaña **Evolución** y exportar el historial a CSV o XLSX.
- **Calibración:** Se ejecuta la primera vez que ingresa un paciente (o desde *Ajustes → Recalibrar*) en dos fases: **4 segundos en reposo** (brazos relajados) y **4 segundos de fuerza máxima**. La app calcula automáticamente el umbral de activación al 35% del rango dinámico, pudiendo ajustarse manualmente o mediante 3 presets (*Alta capacidad* 50%, *Capacidad media* 30%, *Movilidad reducida* 15%).
- **Notas:**
  - **Carga segura:** Cargar las mangas en el dock con su interruptor **encendido** (~1 hora de carga para ~4 horas de autonomía). Nunca conectar el puerto USB nativo del ESP32-C3 con el interruptor encendido.
  - **Colocación:** Limpiar la piel antes de aplicar electrodos descartables nuevos; no colocarlos sobre piel lastimada o irritada.
  - **Datos locales:** Los perfiles e historiales se guardan en el navegador del dispositivo utilizado; exportar periódicamente a CSV/XLSX como respaldo.
  - **Seguridad:** Operar siempre bajo supervisión de un adulto, sin mojar los componentes y utilizando el vehículo en superficies lisas lejos de escaleras.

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
|---|:---:|---|---|
| Sensor EMG | 2 | MyoWare 2.0 (SparkFun DEV-18977) | Captura la señal electromiográfica de superficie (salida envolvente ENV) en ambos brazos. |
| Electrodos descartables | 1 pack (x100 u.) | Ag/AgCl (6 por sesión) | Interfaz adhesiva no invasiva entre la piel del paciente y los sensores MyoWare. |
| Microcontrolador (Mangas y Hub) | 3 | ESP32-C3 SuperMini (2 mangas + 1 central) | Adquisición, filtrado EMG y envío por ESP-NOW en mangas; concentrador central y enlace BLE con la web app. |
| Batería (Mangas) | 2 | LiPo 3,7 V 500 mAh (Honcell HCP602535FC) | Alimentación portátil de las mangas wearables (~4 h de autonomía). |
| Módulo cargador (Mangas) | 2 | TP4056 | Carga y protección de las baterías LiPo de 3,7 V de cada manga. |
| Soporte wearable | 2 juegos | Banda auxética (TPU) + carcasa, tapa y cierre (PLA) impresos en 3D | Sujeción ergonómica al antebrazo infantil y alojamiento de la electrónica. |
| Microcontrolador (Vehículo) | 1 | ESP32 NodeMCU-32S (38 pines) | Recepción de comandos ESP-NOW, control PWM de motores y lógica de seguridad activa. |
| Driver de motores | 1 | Puente H L298N doble canal | Etapa de potencia para controlar dirección y velocidad de los motores y regular 5 V para la lógica. |
| Motores y ruedas | 2 | Motorreductores DC "TT" 6 V + ruedas | Tracción diferencial del vehículo robótico. |
| Sensor de proximidad | 1 | Ultrasónico HC-SR04 | Detección frontal de obstáculos (< 20 cm) para frenado y retroceso automático. |
| Batería (Vehículo) | 1 | LiPo 2S 7,4 V 1500 mAh + cargador B3AC | Alimentación del puente H, motores y electrónica del auto RC. |
| Estructura del vehículo | 1 juego | Chasis, carrocería y rueda loca (PLA 3D) + rodamiento Z 809 | Estructura mecánica del vehículo, alojamiento de módulos y giro suave en el apoyo delantero. |

---

## Esquemáticos / Planos
- Esquematico auto
  ![Plano electrónico auto](Planos/Electronicos/Auto/Proyectofinalconexionauto.jpg)
- Esquematico manga
  ![Plano electrónico manga](Planos/Electronicos/Manga/proyectofinalconexionesmanga.jpg)
- Plano Cuerpo manga
  ![Plano Cuerpo manga](<Planos/Mecanicos/Manga/cuerpo manga.jpg>)
- Plano lengueta manga
  ![Plano lengueta manga](<Planos/Mecanicos/Manga/lengueta_manga.jpg>)
- Plano banda manga
  ![Plano banda manga](<Planos/Mecanicos/Manga/manga_banda.jpg>)
- Plano hebilla manga
  ![Plano hebilla manga](<Planos/Mecanicos/Manga/manga_hebilla.jpg>)
- Plano tapa manga
  ![Plano tapa manga](<Planos/Mecanicos/Manga/tapa_manga.jpg>)
- Plano Base auto
  ![Plano Base auto](<Planos/Mecanicos/Auto/Plano_Base_Auto.jpg>)
- Plano rueda loca explosionado
  ![Plano rueda loca explosionado](<Planos/Mecanicos/Auto/Plano_Rueda_Loca_Explosionado.jpg>)
- Plano guardabarros
  ![Plano guardabarros](<Planos/Mecanicos/Auto/guardabarros.jpg>)
- Plano tapa carroceria
  ![Plano tapa carroceria](<Planos/Mecanicos/Auto/tapa carroceria Dibujo.jpg>)

---

## Fotos / Videos
- Auto y manga  ![Auto y manga](<Multimedia (Imágenes y videos)/Auto_y_manga.jpeg>)
- Auto  ![Auto](<Multimedia (Imágenes y videos)/Auto/Auto_en_perspectiva.jpeg>)
- Manga ![Manga](<Multimedia (Imágenes y videos)/Manga/Manga_completa.jpeg>)
- Video demostración completa
https://drive.google.com/file/d/15Pn4Fw5PlFynmQ8q3XD0VcPoL1lt3JsL/view?usp=sharing


---

## Autor
**[LOMAZZI, Bianca]** — [44650286]  
**[CHIMENTE, Matias]** — [44709249]  
Contacto: [biancalujan58@gmail.com / [LinkedIn](https://www.linkedin.com/in/biancalomazzi/)]

Contacto: [matias.chimente@gmail.com / [LinkedIn](https://www.linkedin.com/in/matias-chimente/)]

---

## Licencia
Uso academico

---

## About 
El presente proyecto consiste en el diseño y desarrollo de un sistema integrado orientado a la rehabilitación motriz de personas con limitaciones en la movilidad de las extremidades superiores.

**PF — SISTEMA DE CONTROL EMG DE REHABILITACION MOTRIZ — FI-UNLZ — 2026 2C — Lomazzi, Chimente**
