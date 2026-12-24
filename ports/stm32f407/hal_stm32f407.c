/*
 * hal_stm32f407.c - hal.h for the STM32F407G-DISC1 board
 *
 * ADC1, I2C1, TIM1, the clock and the buttons are configured by CubeMX in
 * Core/Src/main.c. What CubeMX does not know about is configured here, so that
 * regenerating the project cannot destroy it. Do not assign these in CubeMX:
 *
 *   TIM5       1 MHz time base (no pin)
 *   TIM2_CH1   frequency input           PA15
 *   ADC1_IN11  capacitor under test      PC1
 *   GPIO       capacitor drive, 1 kOhm   PC4
 *   GPIO       capacitor drive, 1 MOhm   PC5
 *   GPIO       capacitor ESR pulse       PE13  (high = on)
 *   TIM1_CH2   charger current reference PE11
 *   GPIO       charger enable            PE12  (high = on)
 *   ADC1_IN12  battery NTC               PC2
 *   IWDG       watchdog, about 3 s
 */
#include "hal.h"
#include "main.h"

extern ADC_HandleTypeDef hadc1;
extern I2C_HandleTypeDef hi2c1;
extern TIM_HandleTypeDef htim1;

#define LOAD_CHANNEL TIM_CHANNEL_1
#define CHARGER_CHANNEL TIM_CHANNEL_2

/* Pin numbers in POWER_GPIO_Port. All of them must be low to be safe, and need
 * external pull-down resistors for the time before the firmware runs. */
#define POWER_GPIO_Port GPIOE
#define LOAD_PWM_PIN 9u
#define CHARGER_PWM_PIN 11u
#define CHARGER_ENABLE_PIN 12u
#define CAP_PULSE_PIN 13u

#define TEMPERATURE_Pin GPIO_PIN_2 /* in CAP_GPIO_Port */

#define FREQ_Pin GPIO_PIN_15
#define FREQ_GPIO_Port GPIOA

#define CAP_ADC_Pin GPIO_PIN_1
#define CAP_GPIO_Port GPIOC
#define CAP_LOW_PIN 4u  /* pin numbers in CAP_GPIO_Port */
#define CAP_HIGH_PIN 5u

#define I2C_SCL_Pin GPIO_PIN_6
#define I2C_SDA_Pin GPIO_PIN_7
#define I2C_GPIO_Port GPIOB
#define I2C_TIMEOUT_MS 20u

#define ADC_TIMEOUT_MS 2u
#define VREFINT_AVERAGE 8u
/* Factory reading of the internal reference at VDDA = 3.3 V (datasheet) */
#define VREFINT_CAL (*(const volatile uint16_t *)0x1FFF7A2Au)
#define VREFINT_CAL_MV 3300u
#define FREQ_MAX_EDGES 30000u /* bounds the interrupt load of PERIOD mode */

/* Values of a two-bit field in GPIOx->MODER */
#define PIN_MODE_OUTPUT 1u
#define PIN_MODE_ANALOG 3u /* used as "high impedance" */

static volatile bool s_emergency; /* outputs are locked until the next reset */

static hal_freq_mode_t s_freq_mode;
static uint32_t s_freq_start_count;
static uint32_t s_freq_start_us;
static volatile uint32_t s_freq_edges;
static volatile uint32_t s_freq_first;
static volatile uint32_t s_freq_last;
static volatile bool s_freq_overrun;

/* ---- helpers ------------------------------------------------------------- */

/* Clock of the timers on APB1: twice PCLK1 unless APB1 is undivided. */
static uint32_t apb1_timer_hz(void)
{
	uint32_t pclk1 = HAL_RCC_GetPCLK1Freq();

	return ((RCC->CFGR & RCC_CFGR_PPRE1) == RCC_CFGR_PPRE1_DIV1) ? pclk1
			: 2u * pclk1;
}

static void set_pin_mode(GPIO_TypeDef *port, uint32_t pin, uint32_t mode)
{
	port->MODER = (port->MODER & ~(3u << (2u * pin))) | (mode << (2u * pin));
}

static void delay_us(uint32_t us)
{
	uint32_t start = hal_micros();

	while (hal_micros() - start < us) {
	}
}

/* ---- system -------------------------------------------------------------- */

static void init_microseconds(void)
{
	__HAL_RCC_TIM5_CLK_ENABLE();
	TIM5->CR1 = 0;
	TIM5->PSC = apb1_timer_hz() / 1000000u - 1u;
	TIM5->ARR = 0xFFFFFFFFu;
	TIM5->EGR = TIM_EGR_UG; /* load the prescaler */
	TIM5->CR1 = TIM_CR1_CEN;
}

static void init_extra_pins(void)
{
	GPIO_InitTypeDef gpio = { 0 };

	__HAL_RCC_GPIOA_CLK_ENABLE();
	__HAL_RCC_GPIOC_CLK_ENABLE();
	__HAL_RCC_TIM2_CLK_ENABLE();

	gpio.Pin = FREQ_Pin;
	gpio.Mode = GPIO_MODE_AF_PP;
	gpio.Pull = GPIO_PULLDOWN;
	gpio.Speed = GPIO_SPEED_FREQ_LOW;
	gpio.Alternate = GPIO_AF1_TIM2;
	HAL_GPIO_Init(FREQ_GPIO_Port, &gpio);

	gpio.Pin = CAP_ADC_Pin | TEMPERATURE_Pin | (1u << CAP_LOW_PIN)
			| (1u << CAP_HIGH_PIN);
	gpio.Mode = GPIO_MODE_ANALOG;
	gpio.Pull = GPIO_NOPULL;
	gpio.Alternate = 0;
	HAL_GPIO_Init(CAP_GPIO_Port, &gpio);

	__HAL_RCC_GPIOE_CLK_ENABLE();
	POWER_GPIO_Port->BSRR = (1u << (CHARGER_ENABLE_PIN + 16u))
			| (1u << (CAP_PULSE_PIN + 16u));
	gpio.Pin = (1u << CHARGER_ENABLE_PIN) | (1u << CAP_PULSE_PIN);
	gpio.Mode = GPIO_MODE_OUTPUT_PP;
	HAL_GPIO_Init(POWER_GPIO_Port, &gpio);
}

/* CubeMX only knows channel 1 of TIM1; channel 2 is set up alike. */
static bool init_charger_pwm(void)
{
	GPIO_InitTypeDef gpio = { 0 };
	TIM_OC_InitTypeDef channel = { 0 };

	channel.OCMode = TIM_OCMODE_PWM1;
	channel.Pulse = 0;
	channel.OCPolarity = TIM_OCPOLARITY_HIGH;
	channel.OCNPolarity = TIM_OCNPOLARITY_HIGH;
	channel.OCIdleState = TIM_OCIDLESTATE_RESET;
	channel.OCNIdleState = TIM_OCNIDLESTATE_RESET;
	if (HAL_TIM_PWM_ConfigChannel(&htim1, &channel, CHARGER_CHANNEL) != HAL_OK
			|| HAL_TIM_PWM_Start(&htim1, CHARGER_CHANNEL) != HAL_OK) {
		return false;
	}

	gpio.Pin = 1u << CHARGER_PWM_PIN;
	gpio.Mode = GPIO_MODE_AF_PP;
	gpio.Pull = GPIO_NOPULL;
	gpio.Speed = GPIO_SPEED_FREQ_LOW;
	gpio.Alternate = GPIO_AF1_TIM1;
	HAL_GPIO_Init(POWER_GPIO_Port, &gpio);
	return true;
}

/* Registers, because the IWDG driver of the ST HAL is not in this project. */
static void init_watchdog(void)
{
	uint32_t start = HAL_GetTick();

	__HAL_DBGMCU_FREEZE_IWDG(); /* see set_duty() */
	IWDG->KR = 0xCCCCu;         /* start (also starts the LSI) */
	IWDG->KR = 0x5555u;         /* unlock */
	IWDG->PR = 4u;              /* LSI / 64, about 500 Hz */
	IWDG->RLR = 1500u;          /* 2.0 s to 5.6 s over the LSI tolerance */
	while (IWDG->SR != 0u && HAL_GetTick() - start < 100u) {
	}
	IWDG->KR = 0xAAAAu;
}

hal_status_t hal_init(void)
{
	init_microseconds();
	init_extra_pins();

	/* PWM runs all the time and "off" is duty 0. Stopping the timer would
	 * leave the pin floating and the current sink undefined. */
	__HAL_TIM_SET_COMPARE(&htim1, LOAD_CHANNEL, 0);
	if (HAL_TIM_PWM_Start(&htim1, LOAD_CHANNEL) != HAL_OK
			|| !init_charger_pwm()) {
		hal_emergency_off();
		return HAL_STATUS_ERROR;
	}

	init_watchdog();
	return HAL_STATUS_OK;
}

uint32_t hal_millis(void)
{
	return HAL_GetTick();
}

uint32_t hal_micros(void)
{
	return TIM5->CNT;
}

void hal_delay_ms(uint32_t ms)
{
	HAL_Delay(ms);
}

void hal_watchdog_kick(void)
{
	IWDG->KR = 0xAAAAu;
}

/* ---- buttons ------------------------------------------------------------- */

bool hal_button_is_pressed(hal_button_t button)
{
	static const struct {
		GPIO_TypeDef *port;
		uint16_t pin;
	} buttons[HAL_BUTTON_COUNT] = {
		[HAL_BUTTON_PLUS] = { PLUS_GPIO_Port, PLUS_Pin },
		[HAL_BUTTON_MINUS] = { MINUS_GPIO_Port, MINUS_Pin },
		[HAL_BUTTON_OK] = { OK_GPIO_Port, OK_Pin },
		[HAL_BUTTON_BACK] = { BACK_GPIO_Port, BACK_Pin },
	};

	if (button >= HAL_BUTTON_COUNT) {
		return false;
	}
	/* The buttons connect the pin to GND. */
	return HAL_GPIO_ReadPin(buttons[button].port, buttons[button].pin)
			== GPIO_PIN_RESET;
}

/* ---- ADC ----------------------------------------------------------------- */

static hal_status_t convert(uint32_t adc_channel, uint16_t *raw)
{
	ADC_ChannelConfTypeDef config = { 0 };
	HAL_StatusTypeDef status;

	config.Channel = adc_channel;
	config.Rank = 1;
	config.SamplingTime = ADC_SAMPLETIME_480CYCLES; /* 23 us, high impedance */
	if (HAL_ADC_ConfigChannel(&hadc1, &config) != HAL_OK
			|| HAL_ADC_Start(&hadc1) != HAL_OK) {
		(void)HAL_ADC_Stop(&hadc1);
		return HAL_STATUS_ERROR;
	}
	status = HAL_ADC_PollForConversion(&hadc1, ADC_TIMEOUT_MS);
	if (status == HAL_OK) {
		*raw = (uint16_t)HAL_ADC_GetValue(&hadc1);
	}
	(void)HAL_ADC_Stop(&hadc1);
	if (status == HAL_OK) {
		return HAL_STATUS_OK;
	}
	return (status == HAL_TIMEOUT) ? HAL_STATUS_TIMEOUT : HAL_STATUS_ERROR;
}

hal_status_t hal_adc_read(hal_adc_channel_t channel, uint16_t *raw)
{
	static const uint32_t channels[HAL_ADC_COUNT] = {
		[HAL_ADC_BATTERY] = ADC_CHANNEL_4,
		[HAL_ADC_CAP] = ADC_CHANNEL_11,
		[HAL_ADC_TEMPERATURE] = ADC_CHANNEL_12,
	};

	if (channel >= HAL_ADC_COUNT) {
		return HAL_STATUS_UNSUPPORTED;
	}
	return convert(channels[channel], raw);
}

/* The supply is the ADC reference; on the Discovery board it is about 3.0 V,
 * not 3.3 V. The internal 1.2 V reference tells what it really is. */
hal_status_t hal_adc_vref_mv(uint32_t *mv)
{
	uint32_t calibration = VREFINT_CAL;
	uint32_t sum = 0;
	uint32_t result;

	/* 1.18..1.24 V at 3.3 V; anything else is a clone or not programmed */
	if (calibration < 1400u || calibration > 1600u) {
		return HAL_STATUS_UNSUPPORTED;
	}
	for (uint32_t i = 0; i <= VREFINT_AVERAGE; i++) {
		uint16_t raw;
		hal_status_t status = convert(ADC_CHANNEL_VREFINT, &raw);

		if (status != HAL_STATUS_OK) {
			return status;
		}
		if (i > 0u) { /* the first one covers the start-up of the reference */
			sum += raw;
		}
	}
	if (sum == 0u) {
		return HAL_STATUS_ERROR;
	}
	result = (VREFINT_CAL_MV * VREFINT_AVERAGE * calibration + sum / 2u) / sum;
	if (result < 1800u || result > 3600u) {
		return HAL_STATUS_ERROR;
	}
	*mv = result;
	return HAL_STATUS_OK;
}

/* ---- electronic load and charger ----------------------------------------- */

static hal_status_t set_duty(uint32_t channel, uint16_t duty)
{
	if (duty > HAL_LOAD_DUTY_MAX) {
		duty = HAL_LOAD_DUTY_MAX;
	}
	/* Halting in the debugger stops the watchdog, but not the PWM. So allow
	 * that only while nothing is switched on; otherwise a breakpoint during a
	 * test ends in a reset, which turns load and charger off. */
	if (duty > 0u) {
		__HAL_DBGMCU_UNFREEZE_IWDG();
	}
	__HAL_TIM_SET_COMPARE(&htim1, channel, duty);
	if (__HAL_TIM_GET_COMPARE(&htim1, LOAD_CHANNEL) == 0u
			&& __HAL_TIM_GET_COMPARE(&htim1, CHARGER_CHANNEL) == 0u) {
		__HAL_DBGMCU_FREEZE_IWDG();
	}

	/* The timer must be running and driving its output. */
	if (s_emergency || (htim1.Instance->CR1 & TIM_CR1_CEN) == 0u
			|| (htim1.Instance->BDTR & TIM_BDTR_MOE) == 0u) {
		return HAL_STATUS_ERROR;
	}
	return HAL_STATUS_OK;
}

hal_status_t hal_load_set_duty(uint16_t duty)
{
	return set_duty(LOAD_CHANNEL, duty);
}

hal_status_t hal_charger_set_duty(uint16_t duty)
{
	hal_status_t status;

	if (duty == 0u) {
		POWER_GPIO_Port->BSRR = 1u << (CHARGER_ENABLE_PIN + 16u);
	}
	status = set_duty(CHARGER_CHANNEL, duty);
	if (duty > 0u && status == HAL_STATUS_OK) {
		POWER_GPIO_Port->BSRR = 1u << CHARGER_ENABLE_PIN;
	}
	return status;
}

/* Take the pins away from the timer and drive them low. Registers only, so that
 * it works in a fault handler. Only a reset gives the pins back. */
void hal_emergency_off(void)
{
	s_emergency = true;
	RCC->AHB1ENR |= RCC_AHB1ENR_GPIOEEN;
	(void)RCC->AHB1ENR; /* wait until the clock is on */
	POWER_GPIO_Port->BSRR = (1u << (LOAD_PWM_PIN + 16u))
			| (1u << (CHARGER_PWM_PIN + 16u))
			| (1u << (CHARGER_ENABLE_PIN + 16u))
			| (1u << (CAP_PULSE_PIN + 16u));
	set_pin_mode(POWER_GPIO_Port, CHARGER_ENABLE_PIN, PIN_MODE_OUTPUT);
	set_pin_mode(POWER_GPIO_Port, LOAD_PWM_PIN, PIN_MODE_OUTPUT);
	set_pin_mode(POWER_GPIO_Port, CHARGER_PWM_PIN, PIN_MODE_OUTPUT);
	set_pin_mode(POWER_GPIO_Port, CAP_PULSE_PIN, PIN_MODE_OUTPUT);
}

/* ---- display bus --------------------------------------------------------- */

/* A slave that lost a clock pulse can hold SDA low for ever, and the F4 I2C
 * block can latch up BUSY. Clock the slave free and restart the peripheral. */
static void recover_i2c(void)
{
	GPIO_InitTypeDef gpio = { 0 };

	(void)HAL_I2C_DeInit(&hi2c1);

	HAL_GPIO_WritePin(I2C_GPIO_Port, I2C_SCL_Pin | I2C_SDA_Pin, GPIO_PIN_SET);
	gpio.Pin = I2C_SCL_Pin | I2C_SDA_Pin;
	gpio.Mode = GPIO_MODE_OUTPUT_OD;
	gpio.Pull = GPIO_NOPULL;
	gpio.Speed = GPIO_SPEED_FREQ_LOW;
	HAL_GPIO_Init(I2C_GPIO_Port, &gpio);

	for (uint32_t i = 0; i < 9u; i++) {
		HAL_GPIO_WritePin(I2C_GPIO_Port, I2C_SCL_Pin, GPIO_PIN_RESET);
		delay_us(5);
		HAL_GPIO_WritePin(I2C_GPIO_Port, I2C_SCL_Pin, GPIO_PIN_SET);
		delay_us(5);
	}
	/* STOP condition: SDA rises while SCL is high */
	HAL_GPIO_WritePin(I2C_GPIO_Port, I2C_SCL_Pin, GPIO_PIN_RESET);
	delay_us(5);
	HAL_GPIO_WritePin(I2C_GPIO_Port, I2C_SDA_Pin, GPIO_PIN_RESET);
	delay_us(5);
	HAL_GPIO_WritePin(I2C_GPIO_Port, I2C_SCL_Pin, GPIO_PIN_SET);
	delay_us(5);
	HAL_GPIO_WritePin(I2C_GPIO_Port, I2C_SDA_Pin, GPIO_PIN_SET);
	delay_us(5);

	(void)HAL_I2C_Init(&hi2c1);
}

hal_status_t hal_i2c_write(uint8_t addr, const uint8_t *data, size_t len)
{
	HAL_StatusTypeDef status = HAL_I2C_Master_Transmit(&hi2c1,
			(uint16_t)(addr << 1), (uint8_t *)data, (uint16_t)len,
			I2C_TIMEOUT_MS);

	if (status == HAL_OK) {
		return HAL_STATUS_OK;
	}
	/* A plain NACK only means that nobody is there; the bus is fine. */
	if (HAL_I2C_GetError(&hi2c1) != HAL_I2C_ERROR_AF) {
		recover_i2c();
	}
	return (status == HAL_TIMEOUT) ? HAL_STATUS_TIMEOUT : HAL_STATUS_ERROR;
}

/* ---- frequency input ----------------------------------------------------- */

static void freq_timer_reset(void)
{
	HAL_NVIC_DisableIRQ(TIM2_IRQn);
	TIM2->CR1 = 0;
	TIM2->DIER = 0;
	TIM2->SMCR = 0;
	TIM2->CCER = 0;
	TIM2->PSC = 0;
	TIM2->ARR = 0xFFFFFFFFu;
}

hal_status_t hal_freq_start(hal_freq_mode_t mode)
{
	freq_timer_reset();
	s_freq_mode = mode;

	if (mode == HAL_FREQ_COUNT) {
		/* Slave mode "external clock 1": the counter is clocked by TI1FP1. */
		TIM2->CCMR1 = TIM_CCMR1_CC1S_0;
		TIM2->SMCR = TIM_SMCR_TS_2 | TIM_SMCR_TS_0 | TIM_SMCR_SMS;
		TIM2->EGR = TIM_EGR_UG;
		TIM2->CR1 = TIM_CR1_CEN;

		__disable_irq();
		s_freq_start_count = TIM2->CNT;
		s_freq_start_us = TIM5->CNT;
		__enable_irq();
	} else {
		/* Input capture on rising edges, ignoring spikes below 95 ns. */
		TIM2->CCMR1 = TIM_CCMR1_CC1S_0 | TIM_CCMR1_IC1F_0 | TIM_CCMR1_IC1F_1;
		TIM2->CCER = TIM_CCER_CC1E;
		TIM2->EGR = TIM_EGR_UG;
		TIM2->SR = 0;
		s_freq_edges = 0;
		s_freq_first = 0;
		s_freq_last = 0;
		s_freq_overrun = false;
		TIM2->DIER = TIM_DIER_CC1IE;
		/* Behind SysTick, so that fast edges cannot stop the clock. */
		HAL_NVIC_SetPriority(TIM2_IRQn, 0, 1);
		HAL_NVIC_ClearPendingIRQ(TIM2_IRQn);
		HAL_NVIC_EnableIRQ(TIM2_IRQn);
		TIM2->CR1 = TIM_CR1_CEN;
	}
	return HAL_STATUS_OK;
}

void TIM2_IRQHandler(void)
{
	uint32_t status = TIM2->SR;

	if ((status & TIM_SR_CC1IF) != 0u) {
		uint32_t capture = TIM2->CCR1; /* also clears CC1IF */

		if (s_freq_edges == 0u) {
			s_freq_first = capture;
		}
		s_freq_last = capture;
		s_freq_edges++;
	}
	if ((status & TIM_SR_CC1OF) != 0u) {
		TIM2->SR = ~TIM_SR_CC1OF;
		s_freq_overrun = true;
	}
	if (s_freq_overrun || s_freq_edges >= FREQ_MAX_EDGES) {
		TIM2->DIER = 0;
	}
}

hal_status_t hal_freq_stop(hal_freq_sample_t *sample)
{
	if (s_freq_mode == HAL_FREQ_COUNT) {
		__disable_irq();
		uint32_t count = TIM2->CNT;
		uint32_t us = TIM5->CNT;
		__enable_irq();

		sample->periods = count - s_freq_start_count;
		sample->ticks = us - s_freq_start_us;
		sample->tick_hz = 1000000u;
		sample->overrun = false;
		freq_timer_reset();
	} else {
		freq_timer_reset(); /* no more interrupts: the variables are stable */
		sample->periods = (s_freq_edges > 0u) ? s_freq_edges - 1u : 0u;
		sample->ticks = s_freq_last - s_freq_first;
		sample->tick_hz = apb1_timer_hz();
		sample->overrun = s_freq_overrun;
	}
	return HAL_STATUS_OK;
}

/* ---- capacitance front end ----------------------------------------------- */

hal_status_t hal_cap_drive(hal_cap_drive_t drive)
{
	GPIO_TypeDef *port = CAP_GPIO_Port;

	set_pin_mode(port, CAP_LOW_PIN, PIN_MODE_ANALOG);
	set_pin_mode(port, CAP_HIGH_PIN, PIN_MODE_ANALOG);
	POWER_GPIO_Port->BSRR = 1u << (CAP_PULSE_PIN + 16u);

	switch (drive) {
	case HAL_CAP_OFF:
		break;
	case HAL_CAP_DISCHARGE:
		port->BSRR = 1u << (CAP_LOW_PIN + 16u);
		set_pin_mode(port, CAP_LOW_PIN, PIN_MODE_OUTPUT);
		break;
	case HAL_CAP_CHARGE_LOW:
		port->BSRR = 1u << CAP_LOW_PIN;
		set_pin_mode(port, CAP_LOW_PIN, PIN_MODE_OUTPUT);
		break;
	case HAL_CAP_CHARGE_HIGH:
		port->BSRR = 1u << CAP_HIGH_PIN;
		set_pin_mode(port, CAP_HIGH_PIN, PIN_MODE_OUTPUT);
		break;
	case HAL_CAP_PULSE:
		POWER_GPIO_Port->BSRR = 1u << CAP_PULSE_PIN;
		break;
	default:
		return HAL_STATUS_UNSUPPORTED;
	}
	return HAL_STATUS_OK;
}
