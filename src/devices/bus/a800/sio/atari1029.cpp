// license:BSD-3-Clause
// copyright-holders: Golden Child
/***************************************************************************

    Atari 1029 80 Column Dot Matrix Printer with Programmable Graphics

    Seikosha Unihammer 7 pin design, fixed 480 dot columns (80 text columns * 6 dots per text column)

    Intel 8039 (128 internal bytes ram)

    2114 ram chip (1024 * 4 bits, effectively 512 bytes),
    enough to buffer an entire 480 column line.

    Printhead moves rightward in sync with a rotating platen.
    An encoder disc generates a sequence of 34 pulses with a 2 pulse gap.
    360 degress of encoder disc will generate 34 pulses and a 2 pulse gap
    (10 degrees of disc = 1 pulse interval) for (36 pulse intervals (34 pulse + 2 solid)).
    9 pulses for each column (7 printing pulses for each dot in the column, 2 non printing pulses).
    4 dot columns per 360 degrees.

    Platen has 18 ridge spikes, so 20 degrees platen rotation per spike
    4 spikes * 20 degrees per spike 80 degrees of platen rotation = 360 degrees of encoder rotation.

    Full 360 degree platen rotation (18 columns) = 4.5 rotations of encoder.

    No paper advance button, relies on knob to advance paper.

    SIO communication is unreliable, must try multiple times to get it to LPRINT.

    If SIO communication gets "stuck" while waiting for the printer to reply,
    pressing the break key (mapped to END) will release it.

    All information comes from a 1029 schematic by Jerzy Sobola.

// pa0 = DATA IN (data to computer from peripheral)
// pa1 = led
// pa2/pa3 = line feed stepper
// pa4 lf power
// pa5 hc
// pa6 dot fire
// pa7 motor


// pin 3 = DATA IN (to computer)   PA0
// pin 7 = COMMAND P2.6
// pin 5 = DATA OUT (from computer)  T0
// pin 10 = READY  (connected to IRQ input)


// TEST = 2.5
// 2.7 = home


100 DIM A$(300)
105 A$(1)=CHR$(27)
106 A$(2)="A"
107 A$(3)=CHR$(1)
108 A$(4)=CHR$(0)
110 FOR I=0 TO 255
120 A$(5+I)=CHR$(I)
130 NEXT I
140 LPRINT A$

***************************************************************************/

#include "emu.h"
#include "atari1029.h"

#include "cpu/mcs48/mcs48.h"
#include "cpu/mcs51/i8051.h"
#include "machine/bitmap_printer.h"

namespace {


class atari1029_device : public device_t, public device_a8sio_card_interface
{
public:
	atari1029_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock);

	static constexpr feature_type unemulated_features() { return feature::PRINTER; }

protected:
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset_after_children() override ATTR_COLD
	{
	//   m_bitmap_printer->m_cr_stepper->set_absolute_position(200);
	}
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;

	virtual void data_out_w(int state) override;
	virtual void command_w(int state) override;
	virtual void ready_w(int state) override;

	void p1_w(u8 data);
	void p2_w(u8 data);
	void io_w(offs_t offset, u8 data);

	u8 p2_r();
	u8 t0_r();
	u8 t1_r();

	u8 io_r(offs_t offset);

private:
	void mem_map(address_map &map) ATTR_COLD;
	[[maybe_unused]] void data_map(address_map &map) ATTR_COLD;
	void io_map(address_map &map) ATTR_COLD;

	required_device<i8039_device> m_cpu;

	optional_device<bitmap_printer_device> m_bitmap_printer;

	TIMER_CALLBACK_MEMBER(cr_tick);
	emu_timer *m_cr_timer;

	s32 m_dotpos = 0;
	u8 m_phase = 0;
	u8 m_motor = 0;

	u8 home() { return (m_dotpos0 < 20); }
	void update_dot();
	u8 m_led = 0;
	u8 m_pin;
	u8 m_lfpw;
	u8 m_hc;

	u8 m_delay_counter;
	int m_rotpos = 0;  // goes to 360
	int m_dotpos0 = 0;  // horizontal position
	u8 m_dotpulse = 0;

	u8 m_2114[1024] = {0};
	u8 m_p2;
	u8 m_command;
	u8 m_data_out;
};

#define PAPER_WIDTH  (60*8.5)
#define PAPER_HEIGHT (11*63)

#define TICKTIMEUS (33)

atari1029_device::atari1029_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: device_t(mconfig, ATARI1029, tag, owner, clock)
	, device_a8sio_card_interface(mconfig, *this)
	, m_cpu(*this, "cpu")
	, m_bitmap_printer(*this, "bitmap_printer")
{
}

void atari1029_device::device_start()
{
	m_cr_timer = timer_alloc(FUNC(atari1029_device::cr_tick), this);
	m_cr_timer->adjust(attotime::from_usec(TICKTIMEUS));

	save_item(NAME(m_2114));
}


void atari1029_device::mem_map(address_map &map)
{
	map(0x0000, 0x0fff).rom().region("cpu", 0);
}

void atari1029_device::data_map(address_map &map)
{
	map.global_mask(0xff);
	map(0x0000, 0x0ff).ram();
}

void atari1029_device::io_map(address_map &map)
{
	map(0x00, 0xff).rw(FUNC(atari1029_device::io_r), FUNC(atari1029_device::io_w));
}



void atari1029_device::data_out_w(int state) // data out from computer, data in to device
{
	m_data_out = !state;
}


void atari1029_device::command_w(int state)  // into device
{
	m_command = !state;
}


void atari1029_device::ready_w(int state)
{
	m_cpu->set_input_line(MCS48_INPUT_IRQ, state ? CLEAR_LINE : ASSERT_LINE);
}


static INPUT_PORTS_START(atari1029)
	PORT_START("TEST")
	PORT_BIT(1, IP_ACTIVE_LOW, IPT_KEYBOARD) PORT_NAME("Test Switch")  PORT_CODE(KEYCODE_ENTER_PAD)
INPUT_PORTS_END

ioport_constructor atari1029_device::device_input_ports() const
{
	return INPUT_PORTS_NAME(atari1029);
}


void atari1029_device::p1_w(u8 data)
{
	m_a8sio->data_in_w(BIT(data, 0));

	m_led = BIT(data, 1);
	m_bitmap_printer->set_led_state(bitmap_printer_device::LED_ONLINE, m_led);

	u8 b0 = BIT(data, 2);
	u8 b1 = BIT(data, 3);

	u8 pfstepper = (~((b1 << 0) |  !b1 << 1 | b0 << 2 | !b0 << 3)) & 0xf;  // clear out the high bits when inverting
	m_bitmap_printer->update_pf_stepper(pfstepper);

	m_hc    = !BIT(data, 5);
	m_pin   = !BIT(data, 6);
	m_motor = !BIT(data, 7);

	if (m_pin)
	{
		m_bitmap_printer->pix(
			m_bitmap_printer->m_ypos + ((m_rotpos / 10) % 9),
			m_dotpos0 + ((m_rotpos / 10) / 9)  ) = 0;  // not m_xpos
	}
}


u8 atari1029_device::t1_r()
{
	u8 retval = m_dotpulse;
	return retval;
}


u8 atari1029_device::t0_r()
{
	u8 retval = m_data_out;
	return retval;
}

u8 atari1029_device::p2_r()
{
	u8 retval = home() << 7 | m_command << 6 | ioport("TEST")->read() << 5  | (m_p2 & 0xf);  // 2.5 is test  2.6 is pin 7 command
	return retval;
}

void atari1029_device::p2_w(u8 data)
{
	m_p2 = data;
}

u8 atari1029_device::io_r(offs_t offset)
{
	u8 retval = 0;
	u16 a8a9 = BIT(m_p2, 0, 2) << 8;
	retval = m_2114[offset | a8a9] & 0xf;
	return retval;
}

void atari1029_device::io_w(offs_t offset, u8 data)
{
	u16 a8a9 = BIT(m_p2, 0, 2) << 8;
	m_2114[offset | a8a9] = data & 0xf;
}

void atari1029_device::device_add_mconfig(machine_config &config)
{
	I8039(config, m_cpu, 10_MHz_XTAL);
	m_cpu->set_addrmap(AS_PROGRAM, &atari1029_device::mem_map);
//  m_cpu->set_addrmap(AS_DATA, &atari1029_device::data_map);  // data is internal ram meomry
	m_cpu->set_addrmap(AS_IO, &atari1029_device::io_map);
	m_cpu->p1_out_cb().set(FUNC(atari1029_device::p1_w));
	m_cpu->p2_out_cb().set(FUNC(atari1029_device::p2_w));
	m_cpu->p2_in_cb().set(FUNC(atari1029_device::p2_r));
	m_cpu->t0_in_cb().set(FUNC(atari1029_device::t0_r));
	m_cpu->t1_in_cb().set(FUNC(atari1029_device::t1_r));

	BITMAP_PRINTER(config, m_bitmap_printer, PAPER_WIDTH, PAPER_HEIGHT, 60, 63);  // do 72 dpi
	m_bitmap_printer->set_pf_stepper_ratio(1,6);  // pf stepper moves at 144 dpi so at 72dpi half steps
	m_bitmap_printer->set_cr_stepper_ratio(1,1);  // was 1/1
}


ROM_START(atari1029)
	ROM_REGION(0x1000, "cpu", 0)
	ROM_LOAD("1029.rom", 0x0000, 0x1000, CRC(19c4f811) SHA1(fea52afd6d832232c8733de3ad6f8209f27d1bb1))
ROM_END

const tiny_rom_entry *atari1029_device::device_rom_region() const
{
	return ROM_NAME(atari1029);
}

void atari1029_device::update_dot()
{
	if (((m_rotpos % 10) < 3) && (m_rotpos < 340))
		m_dotpulse = 1;
	else
		m_dotpulse = 0;
}

TIMER_CALLBACK_MEMBER(atari1029_device::cr_tick)
{
	// clutch disengages the gear mechanism
	// so if hc is on, it will return to left

	if (m_hc)  // motor on   head clutch
	{
		if (m_dotpos0 > 0)
		{
			constexpr double carriage_return_time = .25;
			constexpr int counter_ticks = 1.0 / (480 / carriage_return_time * 33e-6);     // 330us  tick time is 330/10

			m_delay_counter++;
			if (m_delay_counter >= counter_ticks)  // .25 second return (480/.25)   1920 steps / sec    33 us step
			{
				m_delay_counter = 0;
				m_dotpos0--;
			}
			m_bitmap_printer->m_xpos = m_dotpos0 + m_rotpos / 90;
		}
		if (m_motor){m_rotpos++; m_rotpos %= 360; update_dot(); }
	}

	else // if (!m_hc)  then gears are engaged, head moves to the right
	{
		if (m_motor)
		{
			m_rotpos++;  // rotpos in degrees
			if (m_rotpos > 360)
			{
				m_rotpos = 0;
				m_dotpos0 += 4;  // 4 pixels
			}
			m_bitmap_printer-> m_xpos = m_dotpos0 + ((m_rotpos / 10) / 9);
			update_dot();
		}
	}

	m_cr_timer->adjust(attotime::from_usec(TICKTIMEUS));
}

} // anonymous namespace

// device type definition
DEFINE_DEVICE_TYPE_PRIVATE(ATARI1029, device_a8sio_card_interface, atari1029_device, "atari1029", "Atari 1029 Printer")

