#include <stdint.h>
#include "lpc2378.h" 
#include "uart.h"

/* Banderas de interrupcion:
 * bit 0 -> se pulso el boton EINT0
 * bit 1 -> interrumpio el Timer 0
 */
volatile uint8_t flags = 0;

/* Tiempos en milisegundos (1s, 2s, 4s, 8s, 16s, 32s)
 * Como T0PR = 3999 con PCLK = 4 MHz, cada unidad de T0MR0 es 1 ms.
 */
static const uint32_t periodos_ms[] = {1000u, 2000u, 4000u, 8000u, 16000u, 32000u}; // Array (lista) con los 6 tiempos en milisegundos
static const uint8_t num_periodos = 6u; // Para que el programa sepa cuando llega al final de la lista y vuelva a empezar por el primero
volatile uint8_t idx_periodo = 0; // Indice de la posicion actual en la lista

const char* uint8_tToString(uint8_t number) // Esta funcion recibe un numero y lo convierte en string (texto)
{
    static char sNumber[4]; // Se cambia de 3 a 4 porque es un error: uint8_t llega hasta 255, que son 3 digitos+'\0' de caracter final -> debe tener 4
    if(number >= 100) // Si tiene 3 cifras
    {
        sNumber[0] = (number / 100) + '0'; // Sacamos las centenas (el primer digito). El + '0' es porque tiene que ser a partir del valor de '0' de la tabla ASCII
        number %= 100; // Nos quedamos con el resto de la division, es decir, con los digitos siguientes
        if(number >= 10) // (Ej: number era 124, hemos sacado el 1 antes, y ahora nos queda 24)
            sNumber[1] = (number / 10) + '0'; // Sacamos las decenas
        else // (Ej: number era 105, hemos sacado el 1 antes, y ahora nos queda 05)
            sNumber[1] = '0'; // Pues el siguiente caracter es '0'
        number %= 10; // Nos quedamos de nuevo con el resto de la division, y ya solo nos queda el ultimo digito
        sNumber[2] = number + '0'; // Lo guardamos como tercer caracter
        sNumber[3] = 0; // Incluido: al haber corregido el codigo, para ponerle el caracter final que es '\0' o 0 directamente
    }
    else if(number >= 10) // Si number tiene 2 cifras
    {
        sNumber[0] = (number / 10) + '0'; // Se saca el primer digito
        number %= 10; // Nos quedamos con los demas
        sNumber[1] = number + '0'; // Se saca el segundo y ultimo digito
        sNumber[2] = 0; // Se pone el caracter final
    }
    else // Si solo tiene 1 cifra
    {
        sNumber[0] = number + '0'; // Se pone tal cual el numero como caracter
        sNumber[1] = 0; // Y se pone el caracter final
        // sNumber[2] = 0; // Esta linea la eliminamos porque es redundante. En el momento en el que lea el segundo caracter y sea el caracter final, no sigue leyendo
    }

    return sNumber; // Se devuelve la cadena con el numero
}

// Borramos lo siguiente porque hace una espera bloqueante con el Timer 0, apaga el contador al terminar y no encaja con el funcionamiento continuo por interrupciones del reto
/* void delay_ms(uint32_t ms)
{
    if (ms == 0u)
        return;

    T0TCR = 2u;
    T0TCR = 1u;
    while (T0TC < ms)
    {
        // Espera activa
    }
    T0TCR = 0u;
} */

/* Rutina de interrupcion IRQ: salta cuando el VIC avisa */
/* Required by startup.S */
void irq_handler_c(void)
{
    /* Fuente 14 en VICIRQStatus = EINT0 (boton) */
    if (VICIRQStatus & (1u << 14)) // comprueba si el bit 14 de VICIRQStatus esta activo. En el LPC2378, el bit 14 corresponde a la interrupcion externa EINT0 (el boton).
    {
        idx_periodo = (uint8_t)((idx_periodo + 1u) % num_periodos); // Incluido: El reto pide que al pulsar EINT0 cambie ciclicamente el tiempo entre 1, 2, 4, 8, 16 y 32 segundos. Esto suma 1 a idx_periodo y calcula el resto (%) entre num_periodos (6). Asi pasa 0 -> 1 -> 2 -> 3 -> 4 -> 5, y cuando llega a 5 (32 s), (5 + 1) % 6 da 0 (vuelve a 1 s). El (uint8_t) es para ajustar el tipo a 8 bits sin avisos del compilador.
        T0MR0 = periodos_ms[idx_periodo]; // Incluido: Escribe el nuevo tiempo en milisegundos dentro del registro de comparacion T0MR0.
        T0TC = 0;              // El enunciado pide que al pulsar EINT0 se resetee el contador del timer.
        T0IR = 0xFFu;            // Incluido: Por seguridad, si justo al pulsar el boton habia alguna bandera de interrupcion pendiente en el Timer 0, limpiar T0IR evita que quede una interrupcion "colgada" o falsa al cambiar de tiempo.
        flags |= (1u << 0);      // Enciende el bit 0 de flags para avisar al bucle while(1) del main de que se ha pulsado el boton y pueda imprimir el aviso por UART.
        EXTINT = (1u << 0);      // En el LPC2378, las interrupciones externas dejan marcado su flag en EXTINT. Si no escribes 1 en el bit 0 de EXTINT para limpiarlo, la interrupcion del boton se quedaria disparandose una y otra vez.
    }
    /* Fuente 4 en VICIRQStatus = Timer 0 */
    else if(VICIRQStatus & (1u << 4)) // si no fue el boton, comprueba si el bit 4 de VICIRQStatus esta activo (el bit 4 corresponde al Timer 0).
    {
        if(T0IR & (1u << 0)) // comprueba que la interrupcion del Timer 0 vino por el canal MR0 (cuando el contador T0TC llego al valor de T0MR0).
        {
            flags |= (1u << 1); // activa el bit 1 de flags para que el while(1) del main sepa que el timer ha expirado, incremente el contador binario (counter++) y actualice los LEDs y la UART.
            T0IR = (1u << 0); // limpia el flag MR0 en T0IR escribiendo 1 en su bit 0 para que el Timer 0 pueda volver a interrumpir en el siguiente ciclo.
        }   
    }
}

/* Required by startup.S */
void fiq_handler_c(void) //Poner que es esto 
{
    for (;;) {
    }
}

int main(void)
{
    /* Configurar pin P2.10 como EINT0 (bits 21:20 en PINSEL4 -> 01) */
    // En el manual del LPC2378, el pin P2.10 (el boton EINT0) se configura usando exactamente 2 bits en PINSEL4: el bit 21 y el bit 20, y el valor que activa EINT0 es 01.
    // Siguiente linea cambiada: antes era PINSEL4 &= ~(1111111111111111); PINSEL4 &= ~(1 << 21); 
    PINSEL4 &= ~(3u << 20); // Para limpiar solo esos 2 bits sin tocar los demas, usamos el numero 3, porque en binario 3 es 11, y negado 00.
    PINSEL4 |= (1u << 20); // Pone un 1 en el bit 20, dejando la pareja 21:20 en 01 (funcion EINT0).

    /* Puerto 2: bits 0..7 como salida para LEDs; bit 10 (en FIO2DIR1 bit 2) como entrada */
    FIO2DIR0 = 255u; // Pone a 1 los 8 bits a la vez, configurando los 8 LEDs como salida.
    FIO2DIR1 &= ~(1u << 2); // El bit 2 de este registro corresponde a P2.10 (el boton). Con &= ~(1u << 2) ponemos ese bit a 0 para asegurar que el pin del boton sea entrada.
    PINMODE4 &= ~(3u << 20); // Pone a 00 los bits 21:20 de PINMODE4, activando la resistencia interna de pull-up en P2.10 para que el pin tenga un nivel alto estable cuando el boton no esta pulsado (flanco de bajada).

    /* Apagamos todos los LEDs al inicio */
    FIO2CLR0 = 0xFFu; // Escribe unos en los 8 bits de FIO2CLR0 para apagar todos los LEDs al arrancar el programa antes de empezar a mostrar nada.

    lpc_uart myUart1;
    uint8_t err = uart_init(1, 9600, &myUart1);
    if(err == ERR_UART_OK)
    {
        FIO2SET0 = (1u << 0); // Si esta todo correcto enciende el LED 0
    }
    else if (err == ERR_UART_INVALID_UART)
    {
        FIO2SET0 = (1u << 1); // Numero de UART incorrecto encima el LED 1
    }
    else if (err == ERR_UART_INVALID_BAUDS)
    {
        FIO2SET0 = (1u << 2); // Velocidad de bauidos no valida enciende el LED 2
    }
    else
        FIO2SET0 = (1u << 3); // Cualquier otro error enciende el LED 3
    if(myUart1.configured) // Si la UART quedo marcada como configurada, envia el mensaje inicial
        uart_print(&myUart1, "Reto 5 listo (1s -> 2s -> 4s -> 8s -> 16s -> 32s)\r\n"); // Hemos cambiado el mensaje unicamente (antes era "hola, version 2!")

    /* Configurar interrupcion externa EINT0: sensible a flanco de bajada */
    EXTMODE |= (1u << 0); // selecciona modo sensible a flanco (en vez de a nivel) para EINT0 (bit 0). Asi el evento ocurre al cambiar la senal, no de forma continua mientras el pin este en un estado.
    EXTPOLAR &= ~(1u << 0); // pone a 0 el bit 0 de EXTPOLAR para que el flanco sea de bajada (falling edge). Al pulsar el boton de la placa, la senal cae de nivel alto a bajo y ahi dispara la interrupcion.
    EXTINT = (1u << 0); // limpia cualquier marca/bandera previa de EINT0 antes de activar la interrupcion, para no arrancar con una pulsacion "fantasma" de antes.
    VICIntSelect &= ~(1u << 14); // en el VIC, EINT0 es la fuente 14. Poner ese bit a 0 indica que ira como IRQ normal (y no como FIQ, que es la interrupcion rapida de maxima prioridad).
    
    /* Configurar Timer 0: reloj base y preescalador para contar en ms */
    //PCLKSEL0 &= ~(1u << 3); Es un error: En PCLKSEL0, el reloj periferico del Timer 0 se controla con 2 bits (los bits 3 y 2). Si solo se toca el bit 2 sin limpiar ambos bits (3:2), podia dejar un 1 residual en el bit 3 y alterar el divisor de reloj del Timer 0.
    PCLKSEL0 &= ~(3u << 2); 
    PCLKSEL0 |= (1u << 2); // Ya estaba: para dejar el patron 01 en los bits 3:2, seleccionando el reloj base sin dividir
    T0PR = 3999u; // Ya estaba: el preescalador divide el reloj de entrada (4 MHz) entre 3999 + 1 = 4000, logrando que el contador T0TC avance 1 vez cada 1 ms (4.000.000 Hz / 4000 = 1000 Hz).
    T0MR0 = periodos_ms[idx_periodo]; // Antes ponia un tiempo fijo de 5000 ms (5 segundos), mientras que el Reto 5 exige empezar en 1 segundo (1000 ms) y poder ir cambiando ciclicamente entre 1, 2, 4, 8, 16 y 32 segundos al pulsar el boton. Al asignar T0MR0 = periodos_ms[idx_periodo];, el Timer 0 arranca apuntando a 1000 ms y luego, cada vez que pulses el boton, idx_periodo avanzara y actualizaremos T0MR0 con el nuevo periodo.
    T0MCR = 3u;                       // Ya estaba: Activa el bit 0 (generar interrupcion cuando T0TC == T0MR0) y el bit 1 (resetear T0TC a 0 automaticamente al llegar a T0MR0).
    T0IR = 0xFFu;                     // Ya estaba: limpia cualquier bandera pendiente de interrupcion del Timer 0 antes de empezar.
    VICIntSelect &= ~(1u << 4);       // Ya estaba: la fuente 4 del VIC es el Timer 0; poner su bit a 0 la configura como IRQ normal (no FIQ).

    uint8_t counter = 0; // inicializa en 0 el contador binario que se mostrara en los LEDs y por UART cada vez que expire el timer.
    flags = 0; // limpia al inicio la variable compartida de avisos entre las interrupciones y el while(1).

    /* Habilitar interrupciones EINT0 (14) y Timer 0 (4) en el VIC y arrancar Timer 0 */
    VICIntEnable |=(1u << 14); 
    VICIntEnable |=(1u << 4);
    T0TCR = 1u; // arranca el contador del Timer 0 para que empiece a contar milisegundos.
    while(1)
    {
        uart_print(&myUart1, "me voy a dormir! \r\n");
        PCON |= (1u << 0); // pone a 1 el bit 0 de PCON (Idle mode) para detener la CPU hasta que salte una interrupcion (boton o timer).
        if(flags) 
        {
            if (flags & (1u << 0)){
                uart_print(&myUart1, "boton pulsado! Nuevo periodo (s): "); // Solo avisaba de que se habia pulsado el boton, pero en el Reto 5 hay que informar por pantalla de cual es el nuevo periodo seleccionado (1, 2, 4, 8, 16 o 32 segundos).
                uart_print(&myUart1, uint8_tToString((uint8_t)(periodos_ms[idx_periodo] / 1000u))); // Incluido
                uart_print(&myUart1, "\r\n"); // "\r" para empezar por el principio de la linea (si no puede saltar a la linea de abajo pero que se quede como en escalera con la linea anterior)
            }
            //else
            if (flags & (1u << 1)){ // Incluido: cambiamos el else de antes por otro if
                counter++; // Inlcuido: antes estaba fuera del else
                FIO2CLR0 = 0xFFu; // Incluido: antes ponia FIO2CLR0 = ~counter;
                FIO2SET0 = counter; // Incluido: antes estaba fuera del else
                uart_print(&myUart1, "tiempo expirado! Contador: "); // Incluido: hemos cambiado el mensaje que antes era "tiempo expirado!"
                uart_print(&myUart1, uint8_tToString(counter));
                uart_print(&myUart1, "\r\n");
            }

            flags = 0; // Al terminar de procesar lo que desperto al microcontrolador, se resetea flags a 0 para que en la siguiente vuelta del while(1) vuelva a dormirse hasta una nueva interrupcion.
        }
    }
    return 0;
}
