// license:BSD-3-Clause
// copyright-holders:Golden Child
/***************************************************************************

    Atari 1025 80 column dot matrix printer

***************************************************************************/

#include "emu.h"
#include "atari1025.h"

#include "cpu/mcs51/i8051.h"
#include "machine/i8155.h"
#include "machine/bitmap_printer.h"

namespace {

class atari1025_device : public device_t, public device_a8sio_card_interface
{
public:
	atari1025_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock);

	static constexpr feature_type unemulated_features() { return feature::PRINTER; }

protected:
	virtual void device_start() override ATTR_COLD;
	virtual void device_reset_after_children() override ATTR_COLD
	{
		//m_bitmap_printer->m_cr_stepper->set_absolute_position(200);
	}
	virtual ioport_constructor device_input_ports() const override ATTR_COLD;
	virtual void device_add_mconfig(machine_config &config) override ATTR_COLD;
	virtual const tiny_rom_entry *device_rom_region() const override ATTR_COLD;

	virtual void data_out_w(int state) override;
	virtual void command_w(int state) override;
	virtual void ready_w(int state) override;

	void i8155_pa_w(u8 data);
	void i8155_pb_w(u8 data);
	u8 i8155_pc_r();

	void p1_w(u8 data);
	void p3_w(u8 data);
	u8 p3_r();

private:
	void mem_map(address_map &map) ATTR_COLD;
	void data_map(address_map &map) ATTR_COLD;

	required_device<i8051_device> m_cpu;
	required_device<i8155_device> m_i8155;
	required_device<bitmap_printer_device> m_bitmap_printer;

	u8 home() { return m_bitmap_printer->m_xpos < 20; }
	u8 m_command = 0;
	u8 m_ready = 0;
	u8 m_dataout = 0;
};


#define PAPER_WIDTH  (310+70)*2  //
#define PAPER_HEIGHT (11*72)     // 72 dpi * 11 inches


atari1025_device::atari1025_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: device_t(mconfig, ATARI1025, tag, owner, clock)
	, device_a8sio_card_interface(mconfig, *this)
	, m_cpu(*this, "cpu")
	, m_i8155(*this, "i8155")
	, m_bitmap_printer(*this, "bitmap_printer")
{
}

void atari1025_device::device_start()
{
}

void atari1025_device::mem_map(address_map &map)
{
	map(0x0000, 0x0fff).rom().region("cpu", 0);
	map(0x7f00, 0x7fff).rw(m_i8155, FUNC(i8155_device::io_r), FUNC(i8155_device::io_w));
}



void atari1025_device::data_map(address_map &map)
{
	map(0x0000, 0x0fff).rom().region("cpu", 0);
	map(0x7f00, 0x7fff).rw(m_i8155, FUNC(i8155_device::io_r), FUNC(i8155_device::io_w));
	map(0x3f, 0x3fff).rw(m_i8155, FUNC(i8155_device::memory_r), FUNC(i8155_device::memory_w));
}


void atari1025_device::data_out_w(int state) // data out from computer, data in to device
{
	m_dataout = state;
}

void atari1025_device::command_w(int state)  // into device
{
	m_command = state;
}

void atari1025_device::ready_w(int state)
{
	m_ready = state;
}


static INPUT_PORTS_START(atari1025)
	PORT_START("SEL")
	PORT_BIT(1, IP_ACTIVE_LOW, IPT_KEYBOARD) PORT_NAME("Select")  PORT_CODE(KEYCODE_SPACE)

	PORT_START("TEST")
	PORT_CONFNAME(0x1, 0x0, "Test Jumper")
	PORT_CONFSETTING(0x00, DEF_STR(Off))
	PORT_CONFSETTING(0x01, DEF_STR(On))
INPUT_PORTS_END

ioport_constructor atari1025_device::device_input_ports() const
{
	return INPUT_PORTS_NAME(atari1025);
}


void atari1025_device::p1_w(u8 data)
{
	for (u8 i=0;i<7;i++)
		if (!BIT(data, i)) m_bitmap_printer->pix(m_bitmap_printer->m_ypos + i, m_bitmap_printer->m_xpos) = 0;
}

// pb0 = home postion
// pb1 = paper advance switch
// pb2 = data in
// pb3 = command
// pb4 = data out
// pb5 = ready
// pb6 = nc
// pb7 = reset?


void atari1025_device::i8155_pa_w(u8 data)
{
	m_bitmap_printer->update_cr_stepper(bitswap<4>(BIT(~data,4,4),3,1,2,0));
}


void atari1025_device::i8155_pb_w(u8 data)
{
	m_bitmap_printer->update_pf_stepper(bitswap<4>(BIT(~data,4,4),3,1,2,0));
}


u8 atari1025_device::i8155_pc_r()
{
	u8 retval =
			1 << 5 |
			1 << 4 |
			(ioport("TEST")->read() ? 0 : 1) << 3 |
			1 << 2 |
			(ioport("SEL")->read()) << 1 | // pc1 is select
			home() << 0;  // home position
	return retval;
}



void atari1025_device::device_add_mconfig(machine_config &config)
{
	I8051(config, m_cpu, 7.3728_MHz_XTAL);
	m_cpu->set_addrmap(AS_PROGRAM, &atari1025_device::mem_map);
	m_cpu->set_addrmap(AS_DATA, &atari1025_device::data_map);
	m_cpu->port_out_cb<1>().set(FUNC(atari1025_device::p1_w));

	m_cpu->port_in_cb<3>().set(FUNC(atari1025_device::p3_r));
	m_cpu->port_out_cb<3>().set(FUNC(atari1025_device::p3_w));

	I8155(config, m_i8155, 0);
	m_i8155->out_pa_callback().set(FUNC(atari1025_device::i8155_pa_w));
	m_i8155->out_pb_callback().set(FUNC(atari1025_device::i8155_pb_w));
	m_i8155->in_pc_callback().set(FUNC(atari1025_device::i8155_pc_r));

	BITMAP_PRINTER(config, m_bitmap_printer, PAPER_WIDTH, PAPER_HEIGHT, 120, 72);  // do 72 dpi
	m_bitmap_printer->set_pf_stepper_ratio(1,6);  // pf stepper moves at 216 dpi so at 72dpi half steps
	m_bitmap_printer->set_cr_stepper_ratio(1,1);  // was 1/1
}


ROM_START(atari1025)
	ROM_REGION(0x1000, "cpu", 0)
	ROM_LOAD("1025.rom", 0x0000, 0x1000, CRC(46d194b4) SHA1(f606336a3c07038447652c47e93b9401b604c277))
ROM_END

const tiny_rom_entry *atari1025_device::device_rom_region() const
{
	return ROM_NAME(atari1025);
}


//3.0 pin 10 rxd
//3.1 pin 11 txd
//3.2 pin 12 int0
//3.3 pin 13 int1
//3.4 pin 14 t0 = command
// int1 = ready

void atari1025_device::p3_w(u8 data)
{
	m_a8sio->data_in_w(BIT(data, 1));
}

u8 atari1025_device::p3_r()
{
	u8 retval = 0;
	retval = m_dataout << 0 | m_command << 4 | m_ready << 3 | 1 << 5;
	return retval;
}

} // anonymous namespace


// device type definition
DEFINE_DEVICE_TYPE_PRIVATE(ATARI1025, device_a8sio_card_interface, atari1025_device, "atari1025", "Atari 1025 Printer")

