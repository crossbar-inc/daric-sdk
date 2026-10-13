/*
 * bio_i2c.S - I2C master emulated on one BIO core (open-drain via
 * direction toggling; external pull-ups on SDA/SCL are required).
 *
 * Translated instruction-for-instruction from the bio_code!(i2c_driver, ...)
 * block in xous-core libs/xous-bio-bdma/src/i2c.rs.
 *
 * Host protocol (all through the BIO FIFOs, this program runs on core 0):
 *
 * A transaction starts when the host pushes a command word to FIFO0 (TXF0):
 *    bit[0]      r/w. Read = 1, Write = 0 (goes out as the address r/w bit)
 *    bit[7:1]    7-bit device address
 *    bit[14:8]   bytes to write (0-127); count INCLUDES the address byte
 *    bit[21:15]  bytes to read (0-127)
 *    bit[26:22]  BIO bit number for SCL
 *    bit[31:27]  BIO bit number for SDA
 *
 * Outgoing data bytes are pushed by the host into FIFO1 (TXF1); incoming
 * data bytes are popped by the host from FIFO1 (RXF1).
 *
 * On STOP the program pushes one status word to FIFO2 (RXF2):
 *    bit[8:0]    # of bytes ACKed (writes), or (reads - 1)
 *    bit[24:16]  # of bytes NACKed - on a read the final byte is always
 *                NACKed by the master, so a clean read reports exactly 1
 *
 * The quantum clock (QDIV of this core) must be set to 4x the desired SCL
 * rate: each bit cell spends four "mv x20, x0" quantum waits.
 *
 * Because the pins are taken from every command word, one loaded program
 * can serve multiple I2C buses on different BIO pins.
 *
 * Register use:
 *    x1  command word          x9  writes remaining   x14 temp / SDA pin no.
 *    x2  r/w bit               x10 reads remaining    x15 SCL pin no.
 *    x3  TX shift register     x11 RX shift register  x16-x18 FIFO0-2
 *    x4  SDA bitmask           x12 inverted pin mask  x20 quantum wait
 *    x5  SCL bitmask           x13 temp               x21 GPIO in
 *    x6  bit counter           x23 GPIO clear         x24 dir=output
 *    x7  ACK counter           x8  NACK counter       x25 dir=input
 *
 * Deviation from the xous-core original: after every SCL release the
 * program spins until SCL actually reads high ("1:" loops) before
 * proceeding. This provides open-drain clock synchronisation - it waits
 * out both the pull-up RC rise time and slave clock stretching (the
 * CST92xx stretches while preparing read data). The hardware I2C block
 * does this in its shifter; a blind-clocking master reads 0xFF. If a
 * slave holds SCL forever the core spins here and the host driver's
 * timeout recovery restarts it.
 *
 * Must be assembled as RV32I only - no compressed instructions (BIO
 * phantom-rs2 erratum).
 */

    .section .text.start, "ax"
    .globl _start
_start:

90: /* wait for the next command word */
    mv   x1, x16         /* x1 <- initiation command (halts until pushed)  */
    andi x2, x1, 1       /* x2 <- r/w bit. write if 0.                     */
    andi x3, x1, 0xff    /* x3 <- word to send: initially, device address
                            with r/w bit in place                          */
    mv   x9, x1          /* x9 <- writes to transfer                       */
    srli x9, x9, 8
    andi x9, x9, 0x7f
    mv   x10, x1         /* x10 <- reads to transfer                       */
    srli x10, x10, 15
    andi x10, x10, 0x7f
    mv   x15, x1         /* x15 <- SCL pin temp                            */
    srli x15, x15, 22
    andi x15, x15, 0x1f
    mv   x14, x1         /* x14 <- SDA pin temp                            */
    srli x14, x14, 27
    andi x14, x14, 0x1f
    li   x5, 1           /* setup GPIO masks                               */
    sll  x5, x5, x15     /* x5 <- SCL bitmask                              */
    li   x4, 1
    sll  x4, x4, x14     /* x4 <- SDA bitmask                              */
    /* setup gpios */
    mv   x20, x0         /* sync to clock stream                           */
    or   x26, x4, x5     /* set GPIO mask                                  */
    or   x12, x4, x5     /* form bitmask in true sense                     */
    xori x12, x12, -1    /* invert: write 0 to set outputs to low          */
    mv   x23, x12        /* clear SCL/SDA pins to 0 for "output low"       */
    or   x25, x4, x5     /* SCL/SDA to inputs (released -> pulled high)    */
    /* setup done */
    mv   x20, x0         /* sync to clock stream                           */
    li   x7, 0           /* x7 <- ACK counter                              */
    li   x8, 0           /* x8 <- NACK counter                             */

    /* main loop */
26:
    /* START bit */
    mv   x20, x0         /* SCL HS                                         */
1:  mv   x13, x21        /* wait for SCL actually high (stretch/RC)        */
    and  x13, x13, x5
    beq  x13, x0, 1b
    mv   x24, x4         /* SDA <- 0 while SCL is high (start)             */
    mv   x20, x0         /* SCL HS+1 - extra time for repeated start hold,
                            some devices require this                      */
    li   x6, 8           /* x6 <- set loop counter = 8                     */
    mv   x11, x0         /* x11 is read shift register; initialize with 0  */

23:
    mv   x20, x0         /* SCL L0                                         */
    mv   x24, x5         /* SCL <- 0                                       */
    beq  x9, x0, 30f     /* go to 30f if read cycle                        */
    /* write path */
    mv   x20, x0         /* SCL L1                                         */
    andi x14, x3, 0x80   /* x14 (temp) <- extract MSB for sending          */
    slli x3, x3, 1       /* shift data for next iteration                  */
    beq  x14, x0, 20f    /* 20f: send 0                                    */
    mv   x25, x4         /* not taken: SDA <- 1                            */
    j    21f             /* go past send 0                                 */
20:
    mv   x24, x4         /* taken: SDA <- 0                                */
21:
    mv   x20, x0         /* SCL H0                                         */
    mv   x25, x5         /* SCL <- 1                                       */
1:  mv   x13, x21        /* wait for SCL actually high (stretch/RC)        */
    and  x13, x13, x5
    beq  x13, x0, 1b
    mv   x20, x0         /* SCL H1                                         */
    addi x6, x6, -1      /* decrement bit counter                          */
    bne  x6, x0, 23b     /* loop back if we haven't shifted all the bits   */

    /* incoming ACK */
    mv   x20, x0         /* SCL L0                                         */
    mv   x24, x5         /* SCL <- 0                                       */
    mv   x20, x0         /* SCL L1                                         */
    mv   x25, x4         /* SDA is input                                   */
    mv   x20, x0         /* SCL H0                                         */
    mv   x25, x5         /* SCL <- 1                                       */
1:  mv   x13, x21        /* wait for SCL actually high (stretch/RC)        */
    and  x13, x13, x5
    beq  x13, x0, 1b
    mv   x13, x21        /* read GPIO pins                                 */
    and  x13, x4, x13    /* mask just SDA                                  */
    beq  x13, x0, 24f    /* if ack, go to 24f                              */
    addi x8, x8, 1       /*   NACK += 1                                    */
    j    25f
24:
    addi x7, x7, 1       /*   ACK += 1                                     */
    j    25f

    /* read path */
30:
    mv   x25, x4         /* SDA is input                                   */
    mv   x20, x0         /* SCL L1                                         */
    mv   x20, x0         /* SCL H0                                         */
    mv   x25, x5         /* SCL <- 1                                       */
1:  mv   x14, x21        /* wait for SCL actually high (stretch/RC)        */
    and  x14, x14, x5
    beq  x14, x0, 1b
    mv   x20, x0         /* SCL H1                                         */
    mv   x14, x21        /* x14 (temp) <- GPIO pins                        */
    and  x14, x14, x4    /* mask just SDA                                  */
    slli x11, x11, 1     /* x11 <<= 1                                      */
    beq  x14, x0, 40f    /* don't OR in a 1 if SDA is 0                    */
    ori  x11, x11, 1     /*   x11 <- x11 | 1                               */
40:
    addi x6, x6, -1      /* decrement bit counter                          */
    bne  x6, x0, 23b     /* loop back if we haven't shifted all the bits   */
    mv   x17, x11        /* x17 <- read data                               */

    /* outgoing ACK or NACK.
     * Deviation from the xous-core original: SCL must go low BEFORE the
     * SDA direction changes. The original drove/released SDA while SCL
     * was still high after the 8th bit; whenever the slave's last data
     * bit was 1, driving SDA low created a START condition and the slave
     * aborted the read - every byte after the first one ending in binary
     * 1 came back as 0xFF (CST9220, and any spec-compliant device). */
29:
    mv   x20, x0         /* SCL L0                                         */
    mv   x24, x5         /* SCL <- 0                                       */
    mv   x20, x0         /* SCL L1                                         */
    beq  x10, x0, 28f    /* if last iteration, do NACK                     */
    mv   x24, x4         /*    otherwise ACK by SDA as output (low)        */
    addi x7, x7, 1       /*   ACK += 1                                     */
    j    27f
28:
    mv   x25, x4         /* SDA is input (released high; NACK)             */
    addi x8, x8, 1       /*   NACK += 1                                    */
27:
    mv   x20, x0         /* SCL H0                                         */
    mv   x25, x5         /* SCL <- 1                                       */
1:  mv   x13, x21        /* wait for SCL actually high (stretch/RC)        */
    and  x13, x13, x5
    beq  x13, x0, 1b
    j    25f

    /* loop prologue */
25:
    mv   x20, x0         /* SCL H1                                         */
    beq  x9, x0, 60f     /* don't decrement past 0; go to read processing  */
    addi x9, x9, -1      /* if not, decrement total writes to transfer     */
    beq  x9, x0, 60f     /* writes exhausted -> go to read processing      */
    mv   x3, x17         /* x3 <- fetch outgoing byte from FIFO1. Transfer
                            halts here until the host pushes the byte.     */
    j    26b             /* loop back to "DATA bits"                       */
60:
    beq  x10, x0, 50f    /* if x10 is already 0, go to STOP                */
    addi x10, x10, -1    /*    decrement x10 (bytes to read)               */
    j    26b             /* loop back to "DATA bits"                       */

    /* STOP */
50:
    mv   x20, x0         /* SCL L0                                         */
    mv   x24, x5         /* SCL <- 0                                       */
    mv   x24, x4         /* SDA <- 0                                       */
    mv   x20, x0         /* SCL L1                                         */
    mv   x20, x0         /* SCL H1                                         */
    mv   x25, x5         /* SCL is input (SCL -> 1)                        */
1:  mv   x13, x21        /* wait for SCL actually high (stretch/RC)        */
    and  x13, x13, x5
    beq  x13, x0, 1b
    mv   x20, x0         /* SCL H2                                         */
    mv   x25, x4         /* SDA is input (SDA -> 1)                        */

    /* REPORT */
    slli x8, x8, 16      /* shift NACK count into place                    */
    add  x18, x7, x8     /* x18 <- send ACK + NACK counts to FIFO2         */
    j    90b             /* wait for next command                          */
