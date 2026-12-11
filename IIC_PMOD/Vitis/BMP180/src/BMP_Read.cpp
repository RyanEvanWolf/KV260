/******************************************************************************
* Derived from Xilinx xiic_eeprom_example.c (MIT license)
*
* @file BMP_Read.cpp
*
* Interrupt-mode XIic example that talks to a Bosch BMP180 pressure sensor.
* Reads the chip-ID register (0xD0, fixed to 0x55) and the E2PROM calibration
* data, then loops every LOOP_PERIOD_MS reading temperature and pressure and
* calculating altitude using the integer algorithm from the BMP180 datasheet.
*
* BMP180 notes:
*   - 7-bit I2C address is 0x77 (0xEE write / 0xEF read as 8-bit values).
*     XIic_SetAddress() wants the 7-bit form, so use 0x77, NOT 0xEE.
*   - Register pointer is 1 byte (u8).
*   - Read sequence: START, 0xEE, regaddr, (STOP or repeated START),
*                    START, 0xEF, data, NACK, STOP.
*
* This code assumes that no Operating System is being used.
******************************************************************************/

/***************************** Include Files *********************************/

#include "xparameters.h"
#include "xiic.h"
#include "xil_exception.h"
#include "xil_printf.h"
#include "sleep.h"		/* usleep() */
#include <math.h>		/* powf() - make sure libm is linked (-lm) */

#ifdef XPAR_INTC_0_DEVICE_ID
 #include "xintc.h"
#else
 #include "xscugic.h"
#endif

/************************** Constant Definitions *****************************/

#define IIC_DEVICE_ID	XPAR_IIC_0_DEVICE_ID

#ifdef XPAR_INTC_0_DEVICE_ID
 #define INTC_DEVICE_ID	XPAR_INTC_0_DEVICE_ID
 #define IIC_INTR_ID	XPAR_INTC_0_IIC_0_VEC_ID
 #define INTC			XIntc
 #define INTC_HANDLER	XIntc_InterruptHandler
#else
 #define INTC_DEVICE_ID		XPAR_SCUGIC_SINGLE_DEVICE_ID
 #define IIC_INTR_ID		XPAR_FABRIC_IIC_0_VEC_ID
 #define INTC			 	XScuGic
 #define INTC_HANDLER		XScuGic_InterruptHandler
#endif

/* BMP180 7-bit slave address (0xEE >> 1). */
#define BMP180_ADDRESS		0x77

/* BMP180 registers */
#define BMP180_REG_CHIP_ID	0xD0
#define BMP180_REG_SOFT_RST	0xE0
#define BMP180_REG_CTRL_MEAS	0xF4
#define BMP180_REG_OUT_MSB	0xF6
#define BMP180_REG_OUT_LSB	0xF7
#define BMP180_REG_OUT_XLSB	0xF8

#define BMP180_CHIP_ID_VALUE	0x55
#define BMP180_SOFT_RST_VALUE	0xB6

/* Control register values */
#define BMP180_CMD_TEMP		0x2E	/* start temperature conversion */
#define BMP180_TEMP_WAIT_US	5000	/* max conversion time is 4.5 ms */

/* Pressure: oversampling setting 0..3 (higher = lower noise, longer wait) */
#define BMP180_OSS		3
#define BMP180_CMD_PRESSURE	0x34	/* | (OSS << 6) */
/* Max pressure conversion time per OSS 0..3: 4.5/7.5/13.5/25.5 ms, rounded up */
#if   (BMP180_OSS == 0)
 #define BMP180_PRESS_WAIT_US	5000
#elif (BMP180_OSS == 1)
 #define BMP180_PRESS_WAIT_US	8000
#elif (BMP180_OSS == 2)
 #define BMP180_PRESS_WAIT_US	14000
#else
 #define BMP180_PRESS_WAIT_US	26000
#endif

/* Sea-level reference pressure for the altitude calculation (Pa).
 * Set this to the local QNH for a true altitude; 101325 = standard atmosphere. */
#define SEA_LEVEL_PA		101325

/* Time between measurement updates. */
#define LOOP_PERIOD_MS		250

/* Calibration E2PROM: 11 x 16-bit words, MSB first, 0xAA..0xBF */
#define BMP180_REG_CALIB	0xAA
#define BMP180_CALIB_BYTES	22

/* Max polling iterations before we declare the transfer hung (e.g. no ACK). */
#define IIC_WAIT_TIMEOUT	10000000U

/**************************** Type Definitions *******************************/

typedef u8 AddressType;		/* BMP180 uses a 1 byte register pointer */

typedef struct {
	s16 AC1, AC2, AC3;
	u16 AC4, AC5, AC6;
	s16 B1, B2;
	s16 MB, MC, MD;
} Bmp180Calib;

/************************** Function Prototypes ******************************/

int  Bmp180Example(void);
int  Bmp180WriteBytes(u8 *Buf, u16 ByteCount);
int  Bmp180ReadReg(u8 Reg, u8 *BufferPtr, u16 ByteCount);
int  Bmp180WriteReg(u8 Reg, u8 Value);
int  Bmp180ReadCalibration(Bmp180Calib *Cal);
int  Bmp180ReadRawTemp(s32 *Ut);
s32  Bmp180CalcTemp(const Bmp180Calib *Cal, s32 Ut, s32 *B5);
int  Bmp180ReadRawPressure(s32 *Up);
s32  Bmp180CalcPressure(const Bmp180Calib *Cal, s32 Up, s32 B5);
s32  Bmp180CalcAltitudeDm(s32 PressurePa);
static void PrintFixed(const char *Label, s32 Value, s32 Divisor, const char *Unit);

static int  SetupInterruptSystem(XIic *IicInstPtr);
static void SendHandler(XIic *InstancePtr);
static void ReceiveHandler(XIic *InstancePtr);
static void StatusHandler(XIic *InstancePtr, int Event);

/************************** Variable Definitions *****************************/

XIic IicInstance;
INTC Intc;

u8 WriteBuffer[sizeof(AddressType) + 1];

volatile u8 TransmitComplete;
volatile u8 ReceiveComplete;

/************************** Function Definitions *****************************/

int main(void)
{
	int Status;

	Status = Bmp180Example();
	if (Status != XST_SUCCESS) {
		xil_printf("BMP180 Example Failed\r\n");
		return XST_FAILURE;
	}
	xil_printf("Successfully ran BMP180 Example\r\n");
	return XST_SUCCESS;
}

/*****************************************************************************/
/**
* Initializes the IIC controller, then reads the BMP180 chip ID and checks
* it against 0x55.
******************************************************************************/
int Bmp180Example(void)
{
	int Status;
	u8 ChipId = 0;
	XIic_Config *ConfigPtr;
	Bmp180Calib Cal;
	s32 Ut, Up, B5, T, P, AltDm;

	ConfigPtr = XIic_LookupConfig(IIC_DEVICE_ID);
	if (ConfigPtr == NULL) {
		return XST_FAILURE;
	}

	Status = XIic_CfgInitialize(&IicInstance, ConfigPtr,
				    ConfigPtr->BaseAddress);
	if (Status != XST_SUCCESS) {
		return XST_FAILURE;
	}

	Status = SetupInterruptSystem(&IicInstance);
	if (Status != XST_SUCCESS) {
		return XST_FAILURE;
	}

	XIic_SetSendHandler(&IicInstance, &IicInstance,
			    (XIic_Handler) SendHandler);
	XIic_SetRecvHandler(&IicInstance, &IicInstance,
			    (XIic_Handler) ReceiveHandler);
	XIic_SetStatusHandler(&IicInstance, &IicInstance,
			      (XIic_StatusHandler) StatusHandler);

	/*
	 * Point the driver at the BMP180 (7-bit address).
	 */
	Status = XIic_SetAddress(&IicInstance, XII_ADDR_TO_SEND_TYPE,
				 BMP180_ADDRESS);
	if (Status != XST_SUCCESS) {
		return XST_FAILURE;
	}

	/*
	 * Read the chip ID register.
	 */
	Status = Bmp180ReadReg(BMP180_REG_CHIP_ID, &ChipId, 1);
	if (Status != XST_SUCCESS) {
		xil_printf("BMP180: I2C transfer failed (no ACK?)\r\n");
		return XST_FAILURE;
	}

	xil_printf("BMP180 chip ID = 0x%02x (expected 0x%02x)\r\n",
		   ChipId, BMP180_CHIP_ID_VALUE);

	if (ChipId != BMP180_CHIP_ID_VALUE) {
		return XST_FAILURE;
	}

	/*
	 * Calibration data (factory programmed, read once).
	 */
	Status = Bmp180ReadCalibration(&Cal);
	if (Status != XST_SUCCESS) {
		xil_printf("BMP180: calibration read failed\r\n");
		return XST_FAILURE;
	}
	xil_printf("AC1=%d AC2=%d AC3=%d AC4=%u AC5=%u AC6=%u\r\n",
		   Cal.AC1, Cal.AC2, Cal.AC3, Cal.AC4, Cal.AC5, Cal.AC6);
	xil_printf("B1=%d B2=%d MB=%d MC=%d MD=%d\r\n",
		   Cal.B1, Cal.B2, Cal.MB, Cal.MC, Cal.MD);

	xil_printf("Starting measurement loop (%d ms period, OSS=%d)\r\n",
		   LOOP_PERIOD_MS, BMP180_OSS);

	while (1) {
		/*
		 * Temperature first: B5 is needed by the pressure maths.
		 */
		Status = Bmp180ReadRawTemp(&Ut);
		if (Status != XST_SUCCESS) {
			xil_printf("BMP180: temperature read failed\r\n");
			return XST_FAILURE;
		}
		T = Bmp180CalcTemp(&Cal, Ut, &B5);	/* 0.1 degC */

		Status = Bmp180ReadRawPressure(&Up);
		if (Status != XST_SUCCESS) {
			xil_printf("BMP180: pressure read failed\r\n");
			return XST_FAILURE;
		}
		P = Bmp180CalcPressure(&Cal, Up, B5);	/* Pa */
		AltDm = Bmp180CalcAltitudeDm(P);	/* 0.1 m */

		xil_printf("UT=%d UP=%d | ", Ut, Up);
		PrintFixed("T", T, 10, "C");
		PrintFixed("P", P, 100, "hPa");
		PrintFixed("Alt", AltDm, 10, "m");
		xil_printf("\r\n");

		/*
		 * Sleep the remainder of the period (I2C transfer time is
		 * ignored, so the real period is a little longer).
		 */
		usleep(LOOP_PERIOD_MS * 1000 - BMP180_TEMP_WAIT_US -
		       BMP180_PRESS_WAIT_US);
	}

	return XST_SUCCESS;
}

/*****************************************************************************/
/**
* Prints Value/Divisor with the right number of decimals (Divisor 10 or 100),
* handling negatives. xil_printf has no float support.
******************************************************************************/
static void PrintFixed(const char *Label, s32 Value, s32 Divisor,
		       const char *Unit)
{
	s32 Abs = (Value < 0) ? -Value : Value;

	if (Divisor == 100) {
		xil_printf("%s=%s%d.%02d %s  ", Label, (Value < 0) ? "-" : "",
			   Abs / 100, Abs % 100, Unit);
	} else {
		xil_printf("%s=%s%d.%d %s  ", Label, (Value < 0) ? "-" : "",
			   Abs / 10, Abs % 10, Unit);
	}
}

/*****************************************************************************/
/**
* Writes one byte to a BMP180 register (pointer byte + data byte).
******************************************************************************/
int Bmp180WriteReg(u8 Reg, u8 Value)
{
	WriteBuffer[0] = Reg;
	WriteBuffer[1] = Value;
	return Bmp180WriteBytes(WriteBuffer, 2);
}

/*****************************************************************************/
/**
* Reads the 11 calibration words (big-endian) from the E2PROM.
* A word of 0x0000 or 0xFFFF means the read failed / sensor is faulty.
******************************************************************************/
int Bmp180ReadCalibration(Bmp180Calib *Cal)
{
	u8 b[BMP180_CALIB_BYTES];
	u16 w[11];
	int i;

	if (Bmp180ReadReg(BMP180_REG_CALIB, b, BMP180_CALIB_BYTES)
	    != XST_SUCCESS) {
		return XST_FAILURE;
	}

	for (i = 0; i < 11; i++) {
		w[i] = ((u16) b[2 * i] << 8) | b[2 * i + 1];
		if ((w[i] == 0x0000) || (w[i] == 0xFFFF)) {
			return XST_FAILURE;
		}
	}

	Cal->AC1 = (s16) w[0];
	Cal->AC2 = (s16) w[1];
	Cal->AC3 = (s16) w[2];
	Cal->AC4 = w[3];
	Cal->AC5 = w[4];
	Cal->AC6 = w[5];
	Cal->B1  = (s16) w[6];
	Cal->B2  = (s16) w[7];
	Cal->MB  = (s16) w[8];
	Cal->MC  = (s16) w[9];
	Cal->MD  = (s16) w[10];

	return XST_SUCCESS;
}

/*****************************************************************************/
/**
* Starts a temperature conversion (0x2E -> 0xF4), waits, and reads UT from
* 0xF6 (MSB) / 0xF7 (LSB).
******************************************************************************/
int Bmp180ReadRawTemp(s32 *Ut)
{
	u8 d[2];

	if (Bmp180WriteReg(BMP180_REG_CTRL_MEAS, BMP180_CMD_TEMP)
	    != XST_SUCCESS) {
		return XST_FAILURE;
	}

	usleep(BMP180_TEMP_WAIT_US);

	if (Bmp180ReadReg(BMP180_REG_OUT_MSB, d, 2) != XST_SUCCESS) {
		return XST_FAILURE;
	}

	*Ut = ((s32) d[0] << 8) | d[1];
	return XST_SUCCESS;
}

/*****************************************************************************/
/**
* Datasheet integer algorithm. Returns temperature in units of 0.1 degC and
* hands back B5, which the pressure calculation needs.
* (Datasheet example: UT=27898 with the example calibration gives 150.)
******************************************************************************/
s32 Bmp180CalcTemp(const Bmp180Calib *Cal, s32 Ut, s32 *B5)
{
	s32 X1, X2;

	X1 = (s32) ((((s64) (Ut - Cal->AC6)) * Cal->AC5) >> 15);
	X2 = ((s32) Cal->MC * 2048) / (X1 + Cal->MD);
	*B5 = X1 + X2;

	return (*B5 + 8) >> 4;
}

/*****************************************************************************/
/**
* Starts a pressure conversion at BMP180_OSS, waits, and reads UP from
* 0xF6 (MSB), 0xF7 (LSB), 0xF8 (XLSB).
******************************************************************************/
int Bmp180ReadRawPressure(s32 *Up)
{
	u8 d[3];

	if (Bmp180WriteReg(BMP180_REG_CTRL_MEAS,
			   BMP180_CMD_PRESSURE | (BMP180_OSS << 6))
	    != XST_SUCCESS) {
		return XST_FAILURE;
	}

	usleep(BMP180_PRESS_WAIT_US);

	if (Bmp180ReadReg(BMP180_REG_OUT_MSB, d, 3) != XST_SUCCESS) {
		return XST_FAILURE;
	}

	*Up = (((s32) d[0] << 16) | ((s32) d[1] << 8) | d[2])
	      >> (8 - BMP180_OSS);
	return XST_SUCCESS;
}

/*****************************************************************************/
/**
* Datasheet integer algorithm. Returns pressure in Pa.
* (Datasheet example: UP=23843, OSS=0, B5=2399 gives 69964 Pa.)
******************************************************************************/
s32 Bmp180CalcPressure(const Bmp180Calib *Cal, s32 Up, s32 B5)
{
	s32 B3, B6, X1, X2, X3, P;
	u32 B4, B7;

	B6 = B5 - 4000;
	X1 = ((s32) Cal->B2 * ((B6 * B6) >> 12)) >> 11;
	X2 = ((s32) Cal->AC2 * B6) >> 11;
	X3 = X1 + X2;
	B3 = ((((s32) Cal->AC1 * 4 + X3) << BMP180_OSS) + 2) >> 2;

	X1 = ((s32) Cal->AC3 * B6) >> 13;
	X2 = ((s32) Cal->B1 * ((B6 * B6) >> 12)) >> 16;
	X3 = ((X1 + X2) + 2) >> 2;
	B4 = ((u32) Cal->AC4 * (u32) (X3 + 32768)) >> 15;

	B7 = ((u32) Up - (u32) B3) * (u32) (50000 >> BMP180_OSS);
	if (B7 < 0x80000000U) {
		P = (s32) ((B7 * 2) / B4);
	} else {
		P = (s32) ((B7 / B4) * 2);
	}

	X1 = (P >> 8) * (P >> 8);
	X1 = (X1 * 3038) >> 16;
	X2 = (-7357 * P) >> 16;
	P = P + ((X1 + X2 + 3791) >> 4);

	return P;
}

/*****************************************************************************/
/**
* Barometric altitude: 44330 * (1 - (p / p0)^(1/5.255)). Returns 0.1 m units.
******************************************************************************/
s32 Bmp180CalcAltitudeDm(s32 PressurePa)
{
	float Alt = 44330.0f *
		    (1.0f - powf((float) PressurePa / (float) SEA_LEVEL_PA,
				 1.0f / 5.255f));

	return (s32) ((Alt >= 0.0f) ? (Alt * 10.0f + 0.5f)
				    : (Alt * 10.0f - 0.5f));
}

/*****************************************************************************/
static int SetupInterruptSystem(XIic *IicInstPtr)
{
	int Status;

#ifdef XPAR_INTC_0_DEVICE_ID

	Status = XIntc_Initialize(&Intc, INTC_DEVICE_ID);
	if (Status != XST_SUCCESS) {
		return XST_FAILURE;
	}

	Status = XIntc_Connect(&Intc, IIC_INTR_ID,
			       (XInterruptHandler) XIic_InterruptHandler,
			       IicInstPtr);
	if (Status != XST_SUCCESS) {
		return XST_FAILURE;
	}

	Status = XIntc_Start(&Intc, XIN_REAL_MODE);
	if (Status != XST_SUCCESS) {
		return XST_FAILURE;
	}

	XIntc_Enable(&Intc, IIC_INTR_ID);

#else

	XScuGic_Config *IntcConfig;

	IntcConfig = XScuGic_LookupConfig(INTC_DEVICE_ID);
	if (NULL == IntcConfig) {
		return XST_FAILURE;
	}

	Status = XScuGic_CfgInitialize(&Intc, IntcConfig,
				       IntcConfig->CpuBaseAddress);
	if (Status != XST_SUCCESS) {
		return XST_FAILURE;
	}

	XScuGic_SetPriorityTriggerType(&Intc, IIC_INTR_ID, 0xA0, 0x3);

	Status = XScuGic_Connect(&Intc, IIC_INTR_ID,
				 (Xil_InterruptHandler) XIic_InterruptHandler,
				 IicInstPtr);
	if (Status != XST_SUCCESS) {
		return Status;
	}

	XScuGic_Enable(&Intc, IIC_INTR_ID);

#endif

	Xil_ExceptionInit();
	Xil_ExceptionRegisterHandler(XIL_EXCEPTION_ID_INT,
				     (Xil_ExceptionHandler) INTC_HANDLER,
				     &Intc);
	Xil_ExceptionEnable();

	return XST_SUCCESS;
}

/*****************************************************************************/
static void SendHandler(XIic *InstancePtr)
{
	TransmitComplete = 0;
}

static void ReceiveHandler(XIic *InstancePtr)
{
	ReceiveComplete = 0;
}

static void StatusHandler(XIic *InstancePtr, int Event)
{
}

/*****************************************************************************/
/**
* Sends ByteCount bytes from Buf to the currently addressed slave.
* Returns XST_FAILURE on NACK or timeout.
******************************************************************************/
int Bmp180WriteBytes(u8 *Buf, u16 ByteCount)
{
	int Status;
	u32 Timeout = IIC_WAIT_TIMEOUT;

	TransmitComplete = 1;
	IicInstance.Stats.TxErrors = 0;

	Status = XIic_Start(&IicInstance);
	if (Status != XST_SUCCESS) {
		return XST_FAILURE;
	}

	Status = XIic_MasterSend(&IicInstance, Buf, ByteCount);
	if (Status != XST_SUCCESS) {
		XIic_Stop(&IicInstance);
		return XST_FAILURE;
	}

	while ((TransmitComplete) || (XIic_IsIicBusy(&IicInstance) == TRUE)) {
		/* Unlike the EEPROM there is no write cycle to retry: a NACK
		 * here means wrong address / wiring, so bail out. */
		if ((IicInstance.Stats.TxErrors != 0) || (--Timeout == 0)) {
			XIic_Stop(&IicInstance);
			return XST_FAILURE;
		}
	}

	Status = XIic_Stop(&IicInstance);
	if (Status != XST_SUCCESS) {
		return XST_FAILURE;
	}

	return XST_SUCCESS;
}

/*****************************************************************************/
/**
* Reads ByteCount bytes starting at register Reg.
* Step 1: write the register pointer. Step 2: read the data back.
******************************************************************************/
int Bmp180ReadReg(u8 Reg, u8 *BufferPtr, u16 ByteCount)
{
	int Status;
	u32 Timeout = IIC_WAIT_TIMEOUT;

	ReceiveComplete = 1;

	/*
	 * Position the register pointer.
	 */
	WriteBuffer[0] = Reg;
	Status = Bmp180WriteBytes(WriteBuffer, sizeof(AddressType));
	if (Status != XST_SUCCESS) {
		return XST_FAILURE;
	}

	Status = XIic_Start(&IicInstance);
	if (Status != XST_SUCCESS) {
		return XST_FAILURE;
	}

	Status = XIic_MasterRecv(&IicInstance, BufferPtr, ByteCount);
	if (Status != XST_SUCCESS) {
		XIic_Stop(&IicInstance);
		return XST_FAILURE;
	}

	while ((ReceiveComplete) || (XIic_IsIicBusy(&IicInstance) == TRUE)) {
		if (--Timeout == 0) {
			XIic_Stop(&IicInstance);
			return XST_FAILURE;
		}
	}

	Status = XIic_Stop(&IicInstance);
	if (Status != XST_SUCCESS) {
		return XST_FAILURE;
	}

	return XST_SUCCESS;
}
