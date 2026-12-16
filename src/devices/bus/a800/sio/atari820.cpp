// license:BSD-3-Clause
// copyright-holders:Golden Child
/***************************************************************************

    Atari 820 40 column dot matrix printer


a simple test program:

100 DIM A$(40)
110 FOR I = 1 TO 40 : A$(I) = CHR$(64+I) : NEXT I
120 LPRINT A$



// pb0 = home postion
// pb1 = paper advance switch
// pb2 = data in
// pb3 = command
// pb4 = data out
// pb5 = ready
// pb6 = nc
// pb7 = reset?


***************************************************************************/

#include "emu.h"
#include "atari820.h"
#include "cpu/m6502/m6507.h"
#include "machine/bitmap_printer.h"
#include "machine/mos6530.h"


namespace {

class atari820_device : public device_t, public device_a8sio_card_interface
{
public:
	atari820_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock);

	static constexpr feature_type unemulated_features() { return feature::PRINTER; }

protected:
	virtual void device_start() override ATTR_COLD;
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;

	virtual void data_out_w(int state) override;
	virtual void command_w(int state) override;
	virtual void ready_w(int state) override;

	void pa_w(u8 data);
	void pb_w(u8 data);

private:
	void mem_map(address_map &map) ATTR_COLD;

	required_device<m6507_device> m_cpu;
	required_device<mos6532_device> m_pia;
	required_device<bitmap_printer_device> m_bitmap_printer;
	required_ioport m_paper_advance;

	TIMER_CALLBACK_MEMBER(cr_tick);
	emu_timer *m_cr_timer;

	s32 m_dotpos = 0;
	u8 m_phase = 0;
	u8 m_motor = 0;
	u8 home() { return !(m_dotpos < 70); }
};

#define PAPER_WIDTH  (310+70)  //
#define PAPER_HEIGHT (11*72)   // 72 dpi * 11 inches


#define TICKTIMEUS (1321)  // 12900 us / 68 = 15 us

atari820_device::atari820_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: device_t(mconfig, ATARI820, tag, owner, clock)
	, device_a8sio_card_interface(mconfig, *this)
	, m_cpu(*this, "cpu")
	, m_pia(*this, "pia")
	, m_bitmap_printer(*this, "bitmap_printer")
	, m_paper_advance(*this, "PAPER_ADVANCE")
{
}

void atari820_device::device_start()
{
	m_cr_timer = timer_alloc(FUNC(atari820_device::cr_tick), this);
	m_cr_timer->adjust(attotime::from_usec(TICKTIMEUS));
}

void atari820_device::pb_w(u8 data)
{
	m_a8sio->data_in_w(BIT(data, 4));
}

void atari820_device::mem_map(address_map &map)
{
	map(0x0080, 0x00ff).mirror(0x100).m(m_pia, FUNC(mos6532_device::ram_map));
	map(0x0280, 0x029f).m(m_pia, FUNC(mos6532_device::io_map));
	map(0x0800, 0x0fff).mirror(0x1000).rom().region("rom", 0);
}


void atari820_device::data_out_w(int state) // data out from computer, data in to device
{
	m_pia->pb_bit_w<2>(!state);
}

void atari820_device::command_w(int state)  // into device
{
	m_pia->pb_bit_w<3>(!state);
}

void atari820_device::ready_w(int state)
{
	m_pia->pb_bit_w<5>(!state);
}


static INPUT_PORTS_START(atari820)
	PORT_START("PAPER_ADVANCE")
	PORT_BIT(1, IP_ACTIVE_LOW, IPT_KEYBOARD) PORT_NAME("Paper Advance")  PORT_CODE(KEYCODE_SPACE)
INPUT_PORTS_END


ioport_constructor atari820_device::device_input_ports() const
{
	return INPUT_PORTS_NAME(atari820);
}


void atari820_device::pa_w(u8 data)
{
	m_motor = !BIT(data,0);
	for (u8 i=0;i<7;i++)
	{
		if (!BIT(data, i+1)) m_bitmap_printer->pix(m_bitmap_printer->m_ypos + i, m_bitmap_printer->m_xpos) = 0;
	}
}


void atari820_device::device_add_mconfig(machine_config &config)
{
	M6507(config, m_cpu, 4_MHz_XTAL / 4);
	m_cpu->set_addrmap(AS_PROGRAM, &atari820_device::mem_map);

	MOS6532(config, m_pia, 4_MHz_XTAL / 4);
	m_pia->pa_wr_callback().set(FUNC(atari820_device::pa_w));
	m_pia->pb_wr_callback().set(FUNC(atari820_device::pb_w));

	BITMAP_PRINTER(config, m_bitmap_printer, PAPER_WIDTH, PAPER_HEIGHT, 120, 72);  // do 72 dpi
	m_bitmap_printer->set_pf_stepper_ratio(1,6);
	m_bitmap_printer->set_cr_stepper_ratio(1,1);
}


ROM_START(atari820)
	ROM_REGION(0x800, "rom", 0)
	ROM_LOAD("820.rom", 0x000, 0x800, CRC(79e0fea4) SHA1(b28a62f849bfc1a9857be23850589aada7b2e465))
ROM_END


const tiny_rom_entry *atari820_device::device_rom_region() const
{
	return ROM_NAME(atari820);
}


TIMER_CALLBACK_MEMBER(atari820_device::cr_tick)
{
	if (m_motor)
	{
		m_dotpos += (m_phase ? -1 : 1);
	}

	if (m_dotpos > 70 + 40 * 6 + 70)
	{
		m_phase = 1;
	}

	if (m_dotpos <= 0)
	{
		m_phase = 0;
	}

	if (m_dotpos == 10 && m_phase == 1) // feed the paper one line on return carriage
	{
		m_bitmap_printer->m_ypos += 10;
	}

	m_bitmap_printer->m_xpos = m_dotpos;

	m_cr_timer->adjust(attotime::from_usec(TICKTIMEUS));

	m_pia->pb_bit_w<0>(home());
	m_pia->pb_bit_w<1>(m_paper_advance->read());
}


}  // anonymous namespace

// device type definition
DEFINE_DEVICE_TYPE_PRIVATE(ATARI820, device_a8sio_card_interface, atari820_device, "atari820", "Atari 820 Printer")

