/*
 * models.cs - the parts of the bench that Renode has no model for.
 * Written from the data sheets and RM0090, NOT from the firmware sources.
 *
 *   PCF8574_HD44780  the display on the I2C bus
 *   Tim1Pwm          TIM1 channels 1 and 2 in PWM mode 1, MOE and preload
 *   DutyMeter        measures a PWM signal at a pin
 *   AdcWithRC        ADC1 with battery divider, NTC, internal reference and
 *                    the RC network of the capacitance meter with its ESR
 *   Tim2Input        TIM2: external clock mode 1 and input capture on TI1
 */
using System;
using System.Text;
using Antmicro.Renode.Core;
using Antmicro.Renode.Logging;
using Antmicro.Renode.Peripherals.Bus;
using Antmicro.Renode.Peripherals.I2C;
using Antmicro.Renode.Peripherals.Timers;
using Antmicro.Renode.Time;

namespace Antmicro.Renode.Peripherals.CompAnalyzer
{
    /* Virtual time in ticks of a given rate, exact at the current instruction. */
    internal class Clock
    {
        public Clock(IMachine machine, IPeripheral owner, long hz)
        {
            this.machine = machine;
            timer = new LimitTimer(machine.ClockSource, hz, owner, "clock" + hz,
                direction: Direction.Ascending, enabled: true);
        }

        public ulong Now
        {
            get
            {
                if(machine.SystemBus.TryGetCurrentCPU(out var cpu))
                {
                    cpu.SyncTime();
                }
                return timer.Value;
            }
        }

        private readonly IMachine machine;
        private readonly LimitTimer timer;
    }

    /* P0 RS, P1 RW, P2 EN, P3 backlight, P4..P7 D4..D7 */
    public class PCF8574_HD44780 : II2CPeripheral
    {
        public PCF8574_HD44780(IMachine machine)
        {
            us = new Clock(machine, this, 1000000);
            PowerUp();
        }

        /* A display keeps its state when only the MCU is reset. */
        public void Reset()
        {
        }

        public void PowerUp()
        {
            ddram = new byte[0x80];
            for(var i = 0; i < ddram.Length; i++)
            {
                ddram[i] = 0x20;
            }
            port = 0xFF;
            fourBit = false;
            haveHigh = false;
            displayOn = false;
            twoLines = false;
            address = 0;
            cgram = false;
            initNibbles = 0;
            initialised = false;
        }

        public void Write(byte[] data)
        {
            BytesReceived += data.Length;
            foreach(var value in data)
            {
                var falling = (port & 0x04) != 0 && (value & 0x04) == 0;
                if(port == 0xFF)
                {
                    /* All outputs of a PCF8574 are high after power-up. The end
                     * of this read cycle writes nothing; later init repairs it. */
                    falling = false;
                }
                if(falling && ((port ^ value) & 0xF3) != 0)
                {
                    Error("data, RS or RW changed together with the falling edge of EN");
                }
                if(falling)
                {
                    Latch(port);
                }
                port = value;
            }
            LogChange();
        }

        public byte[] Read(int count = 1)
        {
            Error("the firmware must never read the display");
            return new byte[count];
        }

        public void FinishTransmission()
        {
        }

        public string Row(int row)
        {
            var text = new StringBuilder();
            for(var i = 0; i < 16; i++)
            {
                text.Append((char)ddram[(row == 0 ? 0x00 : 0x40) + i]);
            }
            return text.ToString();
        }

        public string Row0 { get { return Row(0); } }
        public string Row1 { get { return Row(1); } }
        public bool Usable { get { return fourBit && displayOn && twoLines && increment; } }
        public bool Backlight { get { return (port & 0x08) != 0; } }
        public long BytesReceived { get; private set; }
        public int Commands { get; private set; }
        public int Characters { get; private set; }
        public int ProtocolErrors { get; private set; }

        /* Put the controller half way through a byte, like a noise pulse on EN. */
        public void InjectNibbleSlip()
        {
            haveHigh = !haveHigh;
            highNibble = 0x40;
        }

        private void Latch(byte pins)
        {
            var nibble = (byte)(pins & 0xF0);
            var rs = (pins & 0x01) != 0;

            if((pins & 0x02) != 0)
            {
                Error("RW high while writing");
            }
            if(!fourBit)
            {
                /* 8-bit mode: D0..D3 are not connected and read as 0. */
                Execute(nibble, rs);
                return;
            }
            if(!haveHigh)
            {
                highNibble = nibble;
                haveHigh = true;
                return;
            }
            haveHigh = false;
            Execute((byte)(highNibble | (nibble >> 4)), rs);
        }

        private void Execute(byte value, bool rs)
        {
            if(rs)
            {
                Characters++;
                if(cgram)
                {
                    return;
                }
                var valid = twoLines ? (address & 0x3F) < 0x28 : address < 0x50;
                if(!valid)
                {
                    Error("character written outside the display RAM");
                }
                ddram[address] = value;
                address = (address + (increment ? 1 : -1)) & 0x7F;
                return;
            }

            Commands++;
            if((value & 0x80) != 0)
            {
                address = value & 0x7F;
                cgram = false;
            }
            else if((value & 0x40) != 0)
            {
                cgram = true;
            }
            else if((value & 0x20) != 0)
            {
                if((value & 0x10) != 0)
                {
                    fourBit = false;
                    initNibbles++;
                }
                else
                {
                    if(!initialised && initNibbles < 3)
                    {
                        Error("4-bit mode without the three 0x3 nibbles");
                    }
                    initialised = true;
                    fourBit = true;
                    haveHigh = false;
                    initNibbles = 0;
                    twoLines = (value & 0x08) != 0;
                }
            }
            else if((value & 0x10) != 0)
            {
                /* cursor / display shift: not used, not modelled */
                Error("unexpected shift command");
            }
            else if((value & 0x08) != 0)
            {
                displayOn = (value & 0x04) != 0;
            }
            else if((value & 0x04) != 0)
            {
                increment = (value & 0x02) != 0;
            }
            else if((value & 0x02) != 0)
            {
                address = 0;
            }
            else if((value & 0x01) != 0)
            {
                for(var i = 0; i < ddram.Length; i++)
                {
                    ddram[i] = 0x20;
                }
                address = 0;
                increment = true;
            }
        }

        private void Error(string text)
        {
            ProtocolErrors++;
            this.Log(LogLevel.Error, "{0:F3} s: {1}", us.Now / 1e6, text);
        }

        private void LogChange()
        {
            var text = "|" + Row0 + "|" + Row1 + "|";
            if(text != lastText)
            {
                lastText = text;
                this.Log(LogLevel.Debug, "{0:F3} s {1}", us.Now / 1e6, text);
            }
        }

        private readonly Clock us;
        private byte[] ddram;
        private byte port;
        private byte highNibble;
        private bool haveHigh;
        private bool initialised;
        private bool fourBit;
        private bool twoLines;
        private bool displayOn;
        private bool increment = true;
        private bool cgram;
        private int address;
        private int initNibbles;
        private string lastText = "";
    }

    /* Input 0 is the pin. Reports the period and high time of the last cycle. */
    public class DutyMeter : IGPIOReceiver
    {
        public DutyMeter(IMachine machine)
        {
            clock = new Clock(machine, this, 168000000);
        }

        public void OnGPIO(int number, bool value)
        {
            var now = clock.Now;
            if(value && !Level)
            {
                PeriodTicks = now - rise;
                rise = now;
                Cycles++;
            }
            else if(!value && Level)
            {
                HighTicks = now - rise;
            }
            Level = value;
        }

        public void Reset()
        {
        }

        public bool Level { get; private set; }
        public ulong PeriodTicks { get; private set; }
        public ulong HighTicks { get; private set; }
        public ulong Cycles { get; private set; }

        private readonly Clock clock;
        private ulong rise;
    }

    /*
     * Channels 1 and 2 of TIM1 up-counting with PSC = 0 in PWM mode 1. A compare
     * value written with the preload bit set takes effect at the next update.
     */
    public class Tim1Pwm : IDoubleWordPeripheral, IKnownSize
    {
        public Tim1Pwm(IMachine machine)
        {
            this.machine = machine;
            outputs = new GPIO[] { new GPIO(), new GPIO() };
            period = new LimitTimer(machine.ClockSource, 168000000, this, "period",
                limit: 0x10000, eventEnabled: true);
            period.LimitReached += OnUpdate;
            compare = new LimitTimer[2];
            for(var i = 0; i < 2; i++)
            {
                var output = outputs[i];
                compare[i] = new LimitTimer(machine.ClockSource, 168000000, this, "compare" + i,
                    limit: 1, workMode: WorkMode.OneShot, eventEnabled: true);
                compare[i].LimitReached += () => output.Set(false);
            }
            Reset();
        }

        public void Reset()
        {
            Array.Clear(regs, 0, regs.Length);
            regs[0x2C / 4] = 0xFFFF;
            Stop();
        }

        public uint ReadDoubleWord(long offset)
        {
            return offset < 0x50 ? regs[offset / 4] : 0;
        }

        public void WriteDoubleWord(long offset, uint value)
        {
            if((machine.SystemBus.ReadDoubleWord(0x40023844) & 1) == 0)
            {
                Error("TIM1 register written while its clock is off");
            }
            if(offset >= 0x50)
            {
                this.LogUnhandledWrite(offset, value);
                return;
            }
            if(offset == 0x10)
            {
                regs[4] &= value;
                return;
            }
            regs[offset / 4] = value;
            var update = offset == 0x14 && (value & 1) != 0;
            regs[5] = 0; /* EGR reads as 0 */
            for(var i = 0; i < 2; i++)
            {
                if(update || (regs[6] & (0x08u << (8 * i))) == 0)
                {
                    active[i] = Ccr(i);
                }
            }
            if(Ccr1 != 0 && Ccr2 != 0)
            {
                Overlaps++;
            }
            Restart();
        }

        /* False: the pins stay low instead of toggling, for long fast runs. */
        public bool Edges { get; set; } = true;
        public uint Ccr1 { get { return Ccr(0); } }
        public uint Ccr2 { get { return Ccr(1); } }
        /* The pin really carries the PWM signal: counter, output and MOE on. */
        public bool Driving { get { return IsDriving(0); } }
        public bool Driving2 { get { return IsDriving(1); } }
        /* Times that load and charger had a duty together. */
        public int Overlaps { get; private set; }
        public int Errors { get; private set; }
        public GPIO Output { get { return outputs[0]; } }
        public GPIO Output2 { get { return outputs[1]; } }
        public long Size { get { return 0x400; } }

        private uint Ccr(int i)
        {
            return regs[0x34 / 4 + i];
        }

        private bool IsDriving(int i)
        {
            var mode = regs[6] >> (8 * i);
            return (regs[0] & 1) != 0 && ((regs[8] >> (4 * i)) & 3) == 1 && (regs[17] & 0x8000) != 0
                && ((mode >> 4) & 7) == 6 && (mode & 3) == 0;
        }

        private void Restart()
        {
            var run = false;
            for(var i = 0; i < 2; i++)
            {
                if(IsDriving(i))
                {
                    /* With a duty of 0 there are no edges: no events needed. */
                    run |= Edges && (active[i] != 0 || Ccr(i) != 0);
                    if(regs[0x28 / 4] != 0)
                    {
                        Error("PSC is not modelled");
                    }
                }
            }
            if(run && !period.Enabled)
            {
                period.Limit = (ulong)(regs[0x2C / 4] & 0xFFFF) + 1;
                period.ResetValue();
                period.Enabled = true;
                OnUpdate();
            }
            else if(!run)
            {
                Stop();
            }
        }

        private void Stop()
        {
            period.Enabled = false;
            for(var i = 0; i < 2; i++)
            {
                active[i] = 0;
                compare[i].Enabled = false;
                outputs[i].Set(false);
            }
        }

        private void OnUpdate()
        {
            var any = false;
            for(var i = 0; i < 2; i++)
            {
                active[i] = IsDriving(i) && Edges ? Ccr(i) : 0;
                compare[i].Enabled = false;
                outputs[i].Set(active[i] != 0);
                any |= active[i] != 0;
                if(active[i] != 0 && active[i] < period.Limit)
                {
                    compare[i].Limit = active[i];
                    compare[i].ResetValue();
                    compare[i].Enabled = true;
                }
            }
            if(!any)
            {
                period.Enabled = false;
            }
        }

        private void Error(string text)
        {
            Errors++;
            this.Log(LogLevel.Error, text);
        }

        private readonly IMachine machine;
        private readonly LimitTimer period;
        private readonly LimitTimer[] compare;
        private readonly GPIO[] outputs;
        private readonly uint[] regs = new uint[0x50 / 4];
        private readonly uint[] active = new uint[2];
    }

    /* The subset of ADC1 that a single software-started conversion needs. */
    public class AdcWithRC : IDoubleWordPeripheral, IKnownSize
    {
        public AdcWithRC(IMachine machine)
        {
            this.machine = machine;
            us = new Clock(machine, this, 84000000);
            done = new LimitTimer(machine.ClockSource, 21000000, this, "conversion",
                limit: 492, workMode: WorkMode.OneShot, eventEnabled: true);
            done.LimitReached += Finish;
            BatteryVolts = 3.20;
            CapacitorFarads = 100e-9;
            Reset();
        }

        public void Reset()
        {
            sr = cr1 = cr2 = smpr1 = smpr2 = sqr1 = sqr3 = dr = 0;
            ccr = 0;
            done.Enabled = false;
        }

        public uint ReadDoubleWord(long offset)
        {
            switch(offset)
            {
                case 0x00: SyncTime(); return sr;
                case 0x04: return cr1;
                case 0x08: return cr2;
                case 0x0C: return smpr1;
                case 0x10: return smpr2;
                case 0x24: return 0xFFF;
                case 0x2C: return sqr1;
                case 0x34: return sqr3;
                case 0x4C:
                    sr &= ~2u;
                    return dr;
                case 0x304: return ccr;
                default:
                    this.LogUnhandledRead(offset);
                    return 0;
            }
        }

        public void WriteDoubleWord(long offset, uint value)
        {
            if((machine.SystemBus.ReadDoubleWord(0x40023844) & (1u << 8)) == 0)
            {
                Error("ADC1 register written while its clock is off");
            }
            switch(offset)
            {
                case 0x00: sr &= value; break;
                case 0x04: cr1 = value; break;
                case 0x08:
                    if((value & 1) != 0 && (cr2 & 1) == 0)
                    {
                        poweredAt = us.Now;
                    }
                    if((value & 1) == 0)
                    {
                        done.Enabled = false;
                    }
                    cr2 = value & ~(1u << 30);
                    if((value & (1u << 30)) != 0)
                    {
                        Start();
                    }
                    break;
                case 0x0C: smpr1 = value; break;
                case 0x10: smpr2 = value; break;
                case 0x2C: sqr1 = value; break;
                case 0x34: sqr3 = value; break;
                case 0x304: ccr = value; break;
                default: this.LogUnhandledWrite(offset, value); break;
            }
        }

        /* PC4, PC5 and PE13 are the drive pins: before the firmware changes them,
         * bring the capacitor voltage up to date with the old state. */
        public void AttachDrivePins(IBusPeripheral port)
        {
            machine.SystemBus.SetHookBeforePeripheralWrite<uint>(port, (value, offset) =>
            {
                SettleCapacitor();
                return value;
            });
        }

        private void SettleCapacitor()
        {
            var now = us.Now;
            var dt = (now - settledAt) / 84e6;
            settledAt = now;
            var moder = machine.SystemBus.ReadDoubleWord(0x40020800);
            var odr = machine.SystemBus.ReadDoubleWord(0x40020814);
            double g = 1.0 / LeakOhms, i = 0;
            if(((moder >> 8) & 3) == 1)
            {
                g += 1.0 / 1000.0;
                i += ((odr >> 4) & 1) * Vdda / 1000.0;
            }
            if(((moder >> 10) & 3) == 1)
            {
                g += 1.0 / 1000000.0;
                i += ((odr >> 5) & 1) * Vdda / 1000000.0;
            }
            if(((machine.SystemBus.ReadDoubleWord(0x40021000) >> 26) & 3) == 1
                && ((machine.SystemBus.ReadDoubleWord(0x40021014) >> 13) & 1) == 1)
            {
                g += 1.0 / 47.0; /* the high-side switch */
                i += Vdda / 47.0;
            }
            var target = i / g;
            var ohms = 1.0 / g + EsrOhms;
            capacitorVolts = target + (capacitorVolts - target) * Math.Exp(-dt / (ohms * CapacitorFarads));
            nodeVolts = capacitorVolts + (target - capacitorVolts) * EsrOhms / ohms;
        }

        public double BatteryVolts { get; set; }
        public double CapacitorFarads { get; set; }
        public double EsrOhms { get; set; }
        public double NtcOhms { get; set; } = 10000.0;
        public double LeakOhms { get; set; } = 1e12;
        public double CapacitorVolts { get { return capacitorVolts; } }
        public bool Dead { get; set; } /* conversions never finish */
        public int Conversions { get; private set; }
        public int Errors { get; private set; }
        public long Size { get { return 0x400; } }

        private void SyncTime()
        {
            var unused = us.Now;
        }

        private void Start()
        {
            var channel = sqr3 & 0x1F;
            var now = us.Now;
            if((cr2 & 1) == 0)
            {
                Error("SWSTART while the ADC is off");
                return;
            }
            if(now - poweredAt < 2 * 84)
            {
                Error(string.Format("conversion started {0} ticks of 84 MHz (t_STAB = 168) after ADON", (long)(now - poweredAt)));
            }
            if(((ccr >> 16) & 3) != 1)
            {
                Error("ADC clock is not PCLK2/4 = 21 MHz");
            }
            CheckPin(channel);
            var code = channel < 10 ? (smpr2 >> (int)(3 * channel)) & 7
                : (smpr1 >> (int)(3 * (channel - 10))) & 7;
            sr |= 1u << 4;
            sr &= ~2u;
            done.Limit = SampleCycles[code] + 12;
            done.ResetValue();
            done.Enabled = !Dead;
        }

        private void Finish()
        {
            double volts;
            switch(sqr3 & 0x1F)
            {
                case 4:
                    volts = Math.Min(Vdda, BatteryVolts * 10.0 / 21.0);
                    break;
                case 11:
                    SettleCapacitor();
                    volts = nodeVolts;
                    break;
                case 12:
                    volts = Vdda * NtcOhms / (NtcOhms + 10000.0);
                    break;
                case 17:
                    volts = 1.21;
                    if((ccr & (1u << 23)) == 0)
                    {
                        Error("internal reference converted while TSVREFE is off");
                    }
                    break;
                default:
                    Error("conversion of an unexpected channel");
                    volts = 0;
                    break;
            }
            dr = (uint)Math.Max(0, Math.Min(4095, Math.Floor(volts / Vdda * 4096)));
            sr |= 2;
            Conversions++;
        }

        private void CheckPin(uint channel)
        {
            if(channel == 17)
            {
                return; /* internal */
            }
            var moder = channel == 4 ? machine.SystemBus.ReadDoubleWord(0x40020000) >> 8
                : machine.SystemBus.ReadDoubleWord(0x40020800) >> (int)(2 * (channel - 10));
            if((moder & 3) != 3)
            {
                Error("the pin of the converted channel is not in analog mode");
            }
        }

        private void Error(string text)
        {
            Errors++;
            this.Log(LogLevel.Error, text);
        }

        private const double Vdda = 3.0; /* what the Discovery board has */
        private static readonly ulong[] SampleCycles = { 3, 15, 28, 56, 84, 112, 144, 480 };
        private readonly IMachine machine;
        private readonly Clock us;
        private readonly LimitTimer done;
        private double capacitorVolts;
        private double nodeVolts;
        private ulong settledAt;
        private ulong poweredAt;
        private uint sr, cr1, cr2, smpr1, smpr2, sqr1, sqr3, dr, ccr;
    }

    /*
     * TIM2 with a square wave at PA15. Implements only what RM0090 describes for
     * an up-counting 32-bit timer with PSC = 0 in internal clock mode and in
     * "external clock mode 1" from TI1FP1, plus input capture 1. The digital
     * filter is not modelled. Anything else that is configured is an error.
     */
    public class Tim2Input : IDoubleWordPeripheral, IKnownSize
    {
        public Tim2Input(IMachine machine)
        {
            this.machine = machine;
            IRQ = new GPIO();
            clock = new Clock(machine, this, 84000000);
            edge = new LimitTimer(machine.ClockSource, 84000000, this, "edge",
                limit: 84000, eventEnabled: true);
            edge.LimitReached += OnEdge;
            Reset();
        }

        public void Reset()
        {
            cr1 = smcr = dier = sr = ccmr1 = ccer = psc = ccr1 = 0;
            arr = 0xFFFFFFFF;
            cntBase = 0;
            startedAt = clock.Now;
            edge.Enabled = false;
            Update();
        }

        /* 0 = no signal */
        public double InputHz
        {
            get { return inputHz; }
            set
            {
                cntBase = Count();
                startedAt = clock.Now;
                inputHz = value;
                ArmEdge();
            }
        }

        public uint ReadDoubleWord(long offset)
        {
            switch(offset)
            {
                case 0x00: return cr1;
                case 0x08: return smcr;
                case 0x0C: return dier;
                case 0x10: return sr;
                case 0x14: return 0;
                case 0x18: return ccmr1;
                case 0x20: return ccer;
                case 0x24: return Count();
                case 0x28: return psc;
                case 0x2C: return arr;
                case 0x34:
                    sr &= ~2u;
                    Update();
                    return ccr1;
                default:
                    this.LogUnhandledRead(offset);
                    return 0;
            }
        }

        public void WriteDoubleWord(long offset, uint value)
        {
            if((machine.SystemBus.ReadDoubleWord(0x40023840) & 1) == 0)
            {
                Error("TIM2 register written while its clock is off");
            }
            var count = Count();
            cntBase = count;
            startedAt = clock.Now;
            switch(offset)
            {
                case 0x00: cr1 = value; break;
                case 0x08: smcr = value; break;
                case 0x0C: dier = value; break;
                case 0x10: sr &= value; break;
                case 0x14:
                    if((value & 1) != 0)
                    {
                        cntBase = 0;
                        sr |= 1;
                    }
                    break;
                case 0x18: ccmr1 = value; break;
                case 0x20: ccer = value; break;
                case 0x24: cntBase = value; break;
                case 0x28: psc = value; break;
                case 0x2C: arr = value; break;
                default: this.LogUnhandledWrite(offset, value); break;
            }
            Update();
            if((cr1 & 1) != 0 && offset == 0x00)
            {
                CheckSetup();
                ArmEdge();
            }
            else if((cr1 & 1) == 0)
            {
                edge.Enabled = false;
            }
        }

        public GPIO IRQ { get; private set; }
        public int Errors { get; private set; }
        public ulong Captures { get; private set; }
        public ulong Overcaptures { get; private set; }
        public long Size { get { return 0x400; } }

        private bool External { get { return (smcr & 7) == 7; } }

        private uint Count()
        {
            if((cr1 & 1) == 0)
            {
                return cntBase;
            }
            var ticks = clock.Now - startedAt;
            if(External)
            {
                return cntBase + (uint)(ulong)(ticks * InputHz / 84e6);
            }
            return cntBase + (uint)ticks;
        }

        private void ArmEdge()
        {
            var capturing = (cr1 & 1) != 0 && !External && (ccer & 1) != 0 && inputHz > 0;
            edge.Enabled = false;
            if(capturing)
            {
                edge.Limit = (ulong)Math.Round(84e6 / inputHz);
                edge.ResetValue();
                edge.Enabled = true;
            }
        }

        private void OnEdge()
        {
            ccr1 = cntBase + (uint)(clock.Now - startedAt);
            if((sr & 2) != 0)
            {
                sr |= 1u << 9;
                Overcaptures++;
            }
            sr |= 2;
            Captures++;
            Update();
        }

        private void Update()
        {
            IRQ.Set((sr & dier & 2) != 0);
        }

        private void CheckSetup()
        {
            var moder = machine.SystemBus.ReadDoubleWord(0x40020000) >> 30;
            var af = machine.SystemBus.ReadDoubleWord(0x40020024) >> 28;
            if(moder != 2 || af != 1)
            {
                Error("PA15 is not switched to AF1 (TIM2_CH1)");
            }
            if((ccmr1 & 3) != 1)
            {
                Error("channel 1 is not an input on TI1");
            }
            if(External && ((smcr >> 4) & 7) != 5)
            {
                Error("trigger is not TI1FP1");
            }
            if((smcr & 7) != 0 && !External)
            {
                Error("slave mode is not modelled");
            }
            if(psc != 0 || arr != 0xFFFFFFFF)
            {
                Error("PSC and ARR are not modelled");
            }
        }

        private void Error(string text)
        {
            Errors++;
            this.Log(LogLevel.Error, text);
        }

        private readonly IMachine machine;
        private readonly Clock clock;
        private readonly LimitTimer edge;
        private double inputHz;
        private ulong startedAt;
        private uint cntBase;
        private uint cr1, smcr, dier, sr, ccmr1, ccer, psc, arr, ccr1;
    }
}
