# Runs inside Renode (IronPython 2.7), started by run.sh. Defines the monitor
# command "run_checks". Drives the buttons, the battery, the capacitor and the
# frequency input, and compares what the display and the registers show.
from Antmicro.Renode.Time import TimeInterval
from Antmicro.Renode.Core.Structure import NumberRegistrationPoint
import System

FAULT_HANDLERS = ["HardFault_Handler", "MemManage_Handler", "BusFault_Handler",
                  "UsageFault_Handler", "NMI_Handler", "Error_Handler", "Default_Handler"]
RAM, RAM_SIZE = 0x20000000, 0x20000
FILL = 0xA5
QUICK = 1
REAL, SLOW = 125, 25  # MIPS
VREFINT_CAL = 0x1FFF7A2A  # 1.21 V at 3.3 V = 1501


class Bench:
    def __init__(self, machine):
        self.m = machine
        self.bus = machine.SystemBus
        self.cpu = machine["sysbus.cpu"]
        self.lcd = machine["sysbus.i2c1.lcd"]
        self.i2c = machine["sysbus.i2c1"]
        self.adc = machine["sysbus.adc1"]
        self.tim1 = machine["sysbus.timer1"]
        self.tim2 = machine["sysbus.timer2"]
        self.pwm = machine["sysbus.gpioPortE.pwmMeter"]
        self.charger = machine["sysbus.gpioPortE.chargerMeter"]
        self.adc.AttachDrivePins(machine["sysbus.gpioPortC"])
        self.adc.AttachDrivePins(machine["sysbus.gpioPortE"])
        self.failures = 0
        self.symbols = {}
        self.faults = []
        self.resets = []
        self.passes = 0
        self.t0 = 0.0
        machine.MachineReset += self.on_reset
        self.add_hooks()
        self.speed(SLOW)

    # Renode is much slower than real time while firmware polls peripherals.
    # Only the capacitance meter needs a CPU of realistic speed.
    def speed(self, mips):
        self.cpu.PerformanceInMips = mips

    def on_reset(self, machine):
        self.resets.append(self.now())

    def add_hooks(self):
        for name in FAULT_HANDLERS:
            self.cpu.AddHook(self.address(name), self.fault_hook(name))

    def fault_hook(self, name):
        def hook(cpu, address):
            if not self.faults or self.faults[-1][1] != name:
                self.faults.append((self.now(), name))
        return hook

    # ---- time ----
    def now(self):
        return self.m.ElapsedVirtualTime.TimeElapsed.TotalSeconds

    def run(self, seconds):
        emulationManager.CurrentEmulation.RunFor(TimeInterval.FromSeconds(seconds))

    def run_until(self, condition, timeout, step=0.02):
        start = self.now()
        while self.now() - start < timeout:
            if condition():
                return True
            self.run(step)
        return condition()

    # ---- board ----
    def address(self, symbol):
        if symbol not in self.symbols:  # Renode forgets them at a reset
            self.symbols[symbol] = self.bus.GetSymbolAddress(symbol) & ~1
        return self.symbols[symbol]

    def word(self, address):
        return self.bus.ReadDoubleWord(address)

    def var(self, symbol):
        return self.word(self.address(symbol))

    def button(self, name):
        return self.m["sysbus.gpioPortA." + name]

    def press(self, name, seconds=0.1):
        self.button(name).Press()
        self.run(seconds)
        self.button(name).Release()
        self.run(0.15)

    def rows(self):
        return self.lcd.Row0, self.lcd.Row1

    def settle(self):
        """An update is sent in pieces of 4 characters: wait for the last one."""
        for i in range(50):
            before = self.lcd.BytesReceived
            self.run(0.02)
            if self.lcd.BytesReceived == before:
                return

    def shown(self):
        return "|%s|%s|" % self.rows()

    # ---- results ----
    def title(self, text):
        print("== %s (t = %.1f s)" % (text, self.now()))

    def check(self, ok, what, observed):
        if not ok:
            self.failures += 1
        print("%s  %s: %s" % ("ok  " if ok else "FAIL", what, observed))

    def screen(self, what, row0, row1):
        self.settle()
        want = "|%-16s|%-16s|" % (row0, row1)
        got = self.shown()
        self.check(got == want, what, got if got == want else "%s, expected %s" % (got, want))

    def number(self, what, text, want, tolerance):
        try:
            got = float(text)
        except ValueError:
            self.check(False, what, "not a number: '%s'" % text)
            return
        error = (got - want) / want * 100
        self.check(abs(error) <= tolerance, what,
                   "%s for %g (%+.2f %%, limit %g %%)" % (text.strip(), want, error, tolerance))


PREFIX = {"p": 1e-12, "n": 1e-9, "u": 1e-6, "m": 1e-3, " ": 1.0, "k": 1e3, "M": 1e6}


def si(text):
    """' 1.234n' -> '1.234e-9' as text, so that number() can report it"""
    try:
        return "%g" % (float(text[:-1]) * PREFIX[text[-1]])
    except (KeyError, ValueError, IndexError):
        return text


def check_startup(b):
    b.title("start-up")
    b.run(0.5)
    b.check(not b.faults and not b.resets, "no fault handler, no reset", "faults %s, resets %s" % (b.faults, b.resets))
    b.check(b.var("SystemCoreClock") == 168000000, "SystemCoreClock (.data copied, then updated)", b.var("SystemCoreClock"))
    pll, cfgr, acr = b.word(0x40023804), b.word(0x40023808), b.word(0x40023C00)
    m, n, p = pll & 63, (pll >> 6) & 511, (((pll >> 16) & 3) + 1) * 2
    mhz = 8.0 / m * n / p if (pll >> 22) & 1 else 0
    b.check(mhz == 168 and (cfgr & 0xFFFC) == 0x9408, "RCC: 8 MHz HSE / %d * %d / %d, CFGR" % (m, n, p),
            "%g MHz, 0x%X (PLL selected, AHB/1, APB1/4, APB2/2)" % (mhz, cfgr))
    b.check((acr & 7) == 5, "flash wait states", acr & 7)
    b.check(b.word(0xE000E014) == 167999, "SysTick reload", b.word(0xE000E014))
    enable = [b.word(a) for a in (0x40023830, 0x40023840, 0x40023844)]
    b.check(enable[0] & 0x9F == 0x9F and enable[1] & 0x10200009 == 0x10200009 and enable[2] & 0x4101 == 0x4101,
            "clocks of GPIOA-E/H, TIM2/5, I2C1, PWR, TIM1, ADC1, SYSCFG", " ".join("0x%08X" % e for e in enable))
    b.screen("splash", "  CompAnalyzer", "")
    tick, us, t = b.var("uwTick"), b.word(0x40000C24), b.now()
    b.run(1.0)
    dt = b.now() - t
    b.check(abs(b.var("uwTick") - tick - dt * 1000) <= 1, "HAL_GetTick over %.3f s" % dt, b.var("uwTick") - tick)
    b.check(abs(b.word(0x40000C24) - us - dt * 1e6) <= 100, "TIM5 microseconds over %.3f s" % dt, b.word(0x40000C24) - us)
    b.screen("main menu", "BAT<       CAP", "IND        FREQ")
    b.check(b.tim1.Driving and b.tim1.Ccr1 == 0 and not b.pwm.Level, "TIM1 running, MOE on, duty 0, PE9 low",
            "CR1 0x%X CCER 0x%X CCMR1 0x%X BDTR 0x%X ARR %d CCR1 %d" % tuple(
                b.word(0x40010000 + r) for r in (0x00, 0x20, 0x18, 0x44, 0x2C, 0x34)))
    i2c = [b.word(0x40005400 + r) for r in (0x04, 0x1C)]
    b.check(i2c[0] & 63 == 42 and i2c[1] == 210, "I2C1 CR2.FREQ and CCR for 100 kHz at 42 MHz", "%d, %d" % (i2c[0] & 63, i2c[1]))
    iwdg = [b.word(0x40003000 + r) for r in (0x04, 0x08)]
    b.check(iwdg == [4, 1500], "IWDG PR and RLR", iwdg)

    # app_tick passes per second
    def count(cpu, address):
        b.passes += 1
    tick_address = b.address("app_tick")
    b.cpu.AddHook(tick_address, count)
    b.run(0.01)
    b.cpu.RemoveHooksAt(tick_address)
    b.check(b.passes > 10, "main loop passes in 10 ms at %d MIPS" % SLOW, b.passes)


def check_buttons(b):
    b.title("buttons")
    want = [("BAT        CAP<", "IND        FREQ"), ("BAT        CAP", "IND<       FREQ"),
            ("BAT        CAP", "IND        FREQ<"), ("BAT<       CAP", "IND        FREQ")]
    for i, rows in enumerate(want):
        b.press("plus")
        b.screen("PLUS %d" % (i + 1), *rows)
    b.press("minus")
    b.screen("MINUS", *want[2])
    b.press("plus")
    for i in range(3):  # 3 ms contact bounce
        b.button("plus").Press()
        b.run(0.003)
        b.button("plus").Release()
        b.run(0.003)
    b.run(0.2)
    b.screen("bouncing PLUS shorter than the debounce time is ignored", *want[3])


def check_capacitance(b):
    b.title("capacitance (RC model 1 kOhm / 1 MOhm on PC4/PC5/PC1)")
    b.press("plus")
    b.press("ok")
    for farads, wait, limit in [(100e-9, 0.6, 1), (1e-6, 1.5, 1), (10e-9, 0.6, 1), (1e-9, 0.6, 1), (100e-6, 5, 1), (1000e-6, 16, 1)]:
        b.adc.CapacitorFarads = farads
        b.speed(REAL)
        b.run(wait)
        b.settle()
        row0, row1 = b.rows()
        b.number("%s %s" % (row0.strip(), row1.strip()), si(row0[3:10]), farads, limit)
    b.speed(REAL)
    b.adc.CapacitorFarads = 470e-6
    b.adc.EsrOhms = 1.0
    b.run(8)
    b.settle()
    b.number("ESR: " + b.shown(), b.lcd.Row1[4:9], 1.0, 5)
    b.adc.EsrOhms = 0.0
    b.speed(SLOW)
    b.adc.CapacitorFarads = 100e-9
    b.adc.LeakOhms = 10.0
    b.run(12)
    b.screen("leaking or shorted capacitor", "CAPACITANCE", "OVER RANGE")
    b.adc.LeakOhms = 1e12
    b.run(2)
    b.press("back")
    b.check((b.word(0x40020800) >> 8) & 0xF == 0xF and not b.word(0x40021014) & 0x2000, "drive pins analog and pulse off after BACK", "GPIOC MODER 0x%08X" % b.word(0x40020800))
    b.press("minus")


def check_frequency(b):
    b.title("frequency (square wave model at PA15 into TIM2)")
    b.press("minus")
    b.press("ok")
    for hz, wait, limit in [(123456, 2, 0.01), (5000000, 2, 0.01), (1000, 6, 0.01), (50, 6, 0.01), (7500, 6, 0.01), (1.5, 6, 0.01)]:
        b.tim2.InputHz = hz
        b.run(wait)
        b.settle()
        b.number(b.lcd.Row1.strip(), b.lcd.Row1[3:].replace("Hz", ""), hz, limit)
    b.tim2.InputHz = 0
    b.run(6)
    b.screen("no input", "FREQUENCY", "NO SIGNAL")
    b.check(b.tim2.Captures > 100, "TIM2 captures taken by the interrupt handler", "%d, overcaptures %d" % (b.tim2.Captures, b.tim2.Overcaptures))
    b.press("back")

    b.title("inductance")
    b.press("minus")
    b.press("ok")
    b.screen("before the first result", "INDUCTANCE", "MEASURING...")
    b.run(4)
    b.screen("no coil", "INDUCTANCE", "NO COIL")
    b.tim2.InputHz = 159154.943  # 1 mH with 1 nF
    b.run(5)
    b.number(b.shown(), si(b.lcd.Row0[3:10]), 1e-3, 0.1)
    b.tim2.InputHz = 0
    b.press("back")
    b.press("minus")
    b.press("minus")
    b.screen("back in the menu", "BAT<       CAP", "IND        FREQ")


def open_setup(b, discharge):
    b.press("ok")
    if discharge:
        b.press("plus")
    b.press("ok")


def check_battery(b):
    b.title("battery")
    b.adc.BatteryVolts = 3.70
    b.press("ok")
    b.screen("battery menu", "Charging<", "Discharging")
    b.press("plus")
    b.press("ok")
    b.screen("discharge setup", "VBAT:03.70V", "CV:03.00<  M:CC")
    b.adc.BatteryVolts = 6.6
    b.run(0.3)
    b.screen("above the range", "VBAT:TOO HIGH", "CV:03.00<  M:CC")
    b.adc.BatteryVolts = 3.70
    b.run(0.3)
    b.check(b.tim1.Ccr1 == 0, "load still off", "CCR1 %d" % b.tim1.Ccr1)
    b.check(b.word(0xE0042008) & 0x1000, "debugger may stop the watchdog", "DBGMCU_APB1_FZ 0x%X" % b.word(0xE0042008))


def charger_enabled(b):
    """PE12 is an output and high"""
    return (b.word(0x40021000) >> 24) & 3 == 1 and bool(b.word(0x40021014) & 0x1000)


def check_charger(b):
    b.title("charger, cell at a constant 3.70 V")
    b.adc.BatteryVolts = 3.70
    open_setup(b, False)
    b.screen("charge setup", "VBAT:03.70V", "CV:04.20< T:05 h")
    b.check(b.tim1.Driving2 and b.tim1.Ccr2 == 0 and not charger_enabled(b), "TIM1 channel 2 running, duty 0, PE12 low", b.tim1.Ccr2)

    def ramp_up():
        start_discharge(b)  # the same buttons start both
        b.run(5)
        b.check(b.tim1.Ccr2 == 1023 and charger_enabled(b), "500 mA of 2000 mA: 20475 * 500 / 10000 = 1023, PE12 high",
                "CCR2 %d, PE12 %s" % (b.tim1.Ccr2, charger_enabled(b)))

    def check_off(what):
        b.check(b.tim1.Ccr2 == 0 and not b.charger.Level and not charger_enabled(b), what,
                "CCR2 %d, PE11 %s, PE12 %s" % (b.tim1.Ccr2, b.charger.Level, charger_enabled(b)))

    ramp_up()
    b.check(b.charger.HighTicks == 1023 and b.charger.PeriodTicks == 4097, "PWM measured at pin PE11",
            "high %d of %d ticks" % (b.charger.HighTicks, b.charger.PeriodTicks))
    b.check(not b.word(0xE0042008) & 0x1000, "debugger cannot stop the watchdog now", "DBGMCU_APB1_FZ 0x%X" % b.word(0xE0042008))
    if b.lcd.Row0.startswith("mAh"):
        b.press("plus")
    b.screen("current and temperature", "I:00500mA    CC", "T: 25C")
    b.press("back")
    check_off("BACK switches the charger off")
    b.screen("result", "STOPPED", "T: 25C")
    b.press("back")

    ramp_up()
    b.adc.BatteryVolts = 6.0
    start = b.now()
    b.run_until(lambda: b.tim1.Ccr2 == 0, 1, 0.01)
    check_off("cell removed, voltage jumps: off after %.2f s" % (b.now() - start))
    b.adc.BatteryVolts = 3.70
    b.run(2)
    b.press("back")

    ramp_up()
    b.adc.NtcOhms = 3000.0  # about 55 degC
    b.run(1)
    check_off("cell too hot")
    b.run(2)
    b.press("back")
    start_discharge(b)
    b.screen("still too hot: refused", "NOT STARTED", "TEMP. / NO NTC")
    b.adc.NtcOhms = 10000.0
    b.press("back")
    b.bus.WriteWord(VREFINT_CAL, 0xFFFF)
    start_discharge(b)
    b.screen("no factory calibration: refused", "NOT STARTED", "NOT AVAILABLE")
    check_off("charger stays off")
    b.bus.WriteWord(VREFINT_CAL, 1501)


def start_discharge(b):
    b.button("ok").Press()
    b.run(1.95)
    early = b.tim1.Ccr1
    b.run(0.15)
    b.button("ok").Release()
    b.run(0.1)
    return early


def check_discharge(b):
    b.title("discharge")
    early = start_discharge(b)
    b.check(early == 0, "CCR1 after 1.95 s of OK", early)
    b.check(b.tim1.Ccr1 == 1055, "CCR1 after 2.1 s of OK, 1100 * 500 / 10000 + 1000 = 1055", b.tim1.Ccr1)
    b.check(b.pwm.HighTicks == 1055 and b.pwm.PeriodTicks == 4097, "PWM measured at pin PE9",
            "high %d of %d ticks at 168 MHz = %.1f kHz" % (b.pwm.HighTicks, b.pwm.PeriodTicks, 168000.0 / max(1, b.pwm.PeriodTicks)))
    b.screen("test page 0", "mAh:00000  00:00", "V:03.20 CV:03.00")
    b.press("plus")
    b.screen("test page 1", "I:00500mA    RUN", "mWh:000000")
    b.check(not b.word(0xE0042008) & 0x1000, "debugger cannot stop the watchdog now", "DBGMCU_APB1_FZ 0x%X" % b.word(0xE0042008))
    b.press("plus", 3)  # held: must not disturb the test
    b.check(b.tim1.Ccr1 == 1055, "CCR1 while PLUS is held", b.tim1.Ccr1)

    start = b.now()
    b.button("back").Press()
    b.run_until(lambda: b.tim1.Ccr1 == 0, 0.2, 0.001)
    took = b.now() - start
    b.check(b.tim1.Ccr1 == 0 and took < 0.1, "BACK switches the load off", "CCR1 %d after %.0f ms" % (b.tim1.Ccr1, took * 1000))
    b.button("back").Release()
    b.run(0.2)
    b.check(not b.pwm.Level and b.tim1.Driving, "PE9 low, still driven by the timer", "level %s" % b.pwm.Level)
    b.check("STOPPED" in b.shown(), "result stays visible", b.shown())
    b.press("back")
    b.check(b.lcd.Row0.startswith("VBAT:"), "second BACK leaves", b.shown())

    b.title("end of discharge at the cutoff voltage")
    start_discharge(b)
    b.adc.BatteryVolts = 2.99
    start = b.now()
    b.run_until(lambda: b.tim1.Ccr1 == 0, 2, 0.01)
    b.check(b.tim1.Ccr1 == 0 and 0.2 <= b.now() - start <= 0.45, "load off after 3 low samples", "%.2f s" % (b.now() - start))
    b.press("plus")
    b.check("END" in b.shown(), "display", b.shown())
    b.run(1.5)  # BACK is ignored at first
    b.press("back")
    start_discharge(b)
    b.screen("battery already low: refused", "NOT STARTED", "BATTERY LOW")
    b.check(b.tim1.Ccr1 == 0, "load stays off", b.tim1.Ccr1)
    b.press("back")
    b.adc.BatteryVolts = 3.20

    b.title("ADC fails during a discharge")
    start_discharge(b)
    b.adc.Dead = True
    start = b.now()
    b.run_until(lambda: b.tim1.Ccr1 == 0, 2, 0.01)
    b.check(b.tim1.Ccr1 == 0, "load off", "after %.2f s" % (b.now() - start))
    b.run(0.3)
    b.check("ADC ERR" in b.shown(), "display", b.shown())
    b.adc.Dead = False
    b.run(1.5)
    b.press("back")


def check_display_faults(b):
    b.title("display faults")
    b.lcd.InjectNibbleSlip()
    b.run(0.3)
    b.press("back")
    b.run(0.2)
    b.screen("noise on EN is repaired at the next screen change", "Charging", "Discharging<")

    b.i2c.Unregister(b.lcd)
    b.lcd.PowerUp()
    b.press("ok")
    b.run(3)
    error = b.word(b.address("hi2c1") + 64)
    b.check(True, "no display (information): ErrorCode of the ST driver", "0x%X" % error)
    b.check(not b.resets, "3 s without display, no reset", "resets %s" % b.resets)
    b.i2c.Register(b.lcd, NumberRegistrationPoint[System.Int32](0x20))
    b.run(7)
    b.screen("display plugged in again comes back", "VBAT:03.20V", "CV:03.00<  M:CC")


def check_soak(b, minutes):
    b.title("%g minutes of discharge, CPU slowed down to 10 MIPS" % minutes)
    start_discharge(b)
    b.tim1.Edges = False
    b.speed(10)
    start = b.now()
    seen = set()
    while b.now() - start < minutes * 60:
        b.run(1)
        seen.add(b.lcd.Row0[:4] + b.lcd.Row1[:4])
        if b.tim1.Ccr1 != 1055 or b.resets or b.faults:
            break
    b.check(b.tim1.Ccr1 == 1055 and not b.resets and not b.faults, "still running",
            "%.0f s, CCR1 %d, resets %s, faults %s" % (b.now() - start, b.tim1.Ccr1, b.resets, b.faults))
    b.check(seen == set(["mAh:V:03", "I:00mWh:"]), "the two pages alternate, no garbage", sorted(seen))
    b.run_until(lambda: b.lcd.Row0.startswith("mAh:"), 10, 0.1)
    hours = (b.now() - start) / 3600
    b.check(abs(int(b.lcd.Row0[4:9]) - 500 * hours) <= 1, "capacity at 500 mA for %.0f s = %.1f mAh" % (hours * 3600, 500 * hours), b.shown())
    b.tim1.Edges = True
    b.speed(SLOW)


def patch(b, symbol, opcode):
    address = b.address(symbol)
    old = b.bus.ReadWord(address)
    b.bus.WriteWord(address, opcode)
    return lambda: b.bus.WriteWord(address, old)


def check_fault(b, discharge, hard):
    who = "load" if discharge else "charger"
    b.title("%s while the %s is on" % ("undefined instruction" if hard else "endless loop", who))
    b.resets[:] = []
    b.faults[:] = []
    open_setup(b, discharge)
    start_discharge(b)
    b.run(4)
    ccr, meter, pin = (lambda: b.tim1.Ccr1, b.pwm, 9) if discharge else (lambda: b.tim1.Ccr2, b.charger, 11)
    want = 1055 if discharge else 1023
    b.check(ccr() == want, who + " on before", ccr())
    b.run(0.013)
    restore = patch(b, "app_tick", 0xDE00 if hard else 0xE7FE)  # udf #0 or b .
    start = b.now()
    if hard:
        b.run(0.05)
        moder, odr = b.word(0x40021000), b.word(0x40021014)
        b.check([f[1] for f in b.faults] == ["HardFault_Handler"], "fault handler reached", b.faults)
        for p in (9, 11, 12, 13):
            b.check((moder >> (2 * p)) & 3 == 1 and not odr & (1 << p), "PE%d is an output driven low" % p,
                    "MODER 0x%08X ODR 0x%04X" % (moder, odr))
        b.check(not meter.Level, "pin PE%d" % pin, meter.Level)
    b.run_until(lambda: b.resets, 6)
    took = (b.resets[0] if b.resets else b.now()) - start
    restore()
    b.check(len(b.resets) == 1 and 2.5 < took < 3.5, "watchdog reset (nominal LSI 32 kHz: 3.0 s)", "%s after %.2f s" % (b.resets, took))
    b.run(1.5)
    b.check(b.tim1.Ccr1 == 0 and b.tim1.Ccr2 == 0 and not b.pwm.Level and not b.charger.Level and not charger_enabled(b),
            "load and charger off after the reset", "CCR1 %d, CCR2 %d" % (b.tim1.Ccr1, b.tim1.Ccr2))
    b.screen("application restarted", "BAT<       CAP", "IND        FREQ")


def stack_used(b):
    end = b.address("_ebss")
    data = b.bus.ReadBytes(end, RAM + RAM_SIZE - end)
    free = 0
    while data[free] == FILL:
        free += 1
    return len(data) - free, free


def totals(b):
    b.title("totals")
    used, free = stack_used(b)
    b.check(used < 0x400, "deepest stack use, linker script reserves 1024", "%d bytes" % used)
    b.check(b.lcd.ProtocolErrors == 0, "HD44780 protocol errors", "%d in %d commands, %d characters" % (b.lcd.ProtocolErrors, b.lcd.Commands, b.lcd.Characters))
    b.check(b.adc.Errors + b.tim1.Errors + b.tim2.Errors == 0, "ADC/TIM1/TIM2 usage errors", "ADC %d, TIM1 %d, TIM2 %d; %d conversions" % (b.adc.Errors, b.tim1.Errors, b.tim2.Errors, b.adc.Conversions))
    b.check(b.tim1.Overlaps == 0, "load and charger on together", b.tim1.Overlaps)


def mc_run_checks(group, minutes):
    b = Bench(self.Machine)
    # Nothing may rely on RAM that happens to be zero, as it is in an emulator.
    b.bus.WriteBytes(System.Array[System.Byte]([FILL] * RAM_SIZE), RAM)
    b.bus.WriteWord(VREFINT_CAL, 1501)
    if group == "start":
        check_startup(b)
        check_buttons(b)
    else:
        b.run(1.5)  # splash
    if group == "capacitance":
        check_capacitance(b)
    elif group == "frequency":
        check_frequency(b)
    elif group == "charger":
        check_charger(b)
    elif group == "discharge":
        check_battery(b)
        check_discharge(b)
        check_display_faults(b)
    elif group == "soak":
        open_setup(b, True)
        check_soak(b, float(minutes))
    totals(b)
    if group.startswith("fault"):
        check_fault(b, "load" in group, "hard" in group)
    else:
        b.check(not b.resets and not b.faults, "no reset, no fault handler", "%s %s" % (b.resets, b.faults))
    print("RESULT: %d failed" % b.failures)
