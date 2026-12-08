// license:BSD-3-Clause
// copyright-holders:Golden Child
/**********************************************************************

    Alphacom VP42 Thermal Printer

IEC communication seems to stop and hang after a few lines have printed

emu.keypost("100 OPEN 1,4,0 \n 110 FOR I=1 TO 100 : PRINT#1,\"Alphacom VP42     Line \";I : NEXT I : CLOSE 1\nRUN\n")

    keypad 0 = paper advance
    keypad 7 = reset printer

    self test: hold down keypad 0 (paper advance) while pressing keypad 7 (reset printer)

Uses Olivetti PU1840
similar to novag printer mechanism
https://github.com/goldnchild/mame/tree/novag_printer_test
references:
https://forums.atariage.com/topic/323929-aquarius-printer-technical-info-and-reverse-engineering/
https://forums.atariage.com/topic/175092-intellivision-printer/


Printerfacing article by Peter Faff in Personal Computer World 3/1981   PU1840
https://archive.org/details/PersonalComputerWorld1981-03/page/70/mode/2up


There's a good synopsis of the various Olivetti thermal printers in a series in Personal Computing from 1981 called "Printerfacing":

https://archive.org/details/PersonalComputerWorld1980-12/page/84/mode/2up (series introduction)
https://archive.org/details/PersonalComputerWorld1981-01/page/96/mode/2up (TI thermal, Olivetti PU-1800)
https://archive.org/details/PersonalComputerWorld1981-02/page/62/mode/2up (Star DP-822, National EUY)
https://archive.org/details/PersonalComputerWorld1981-03/page/70/mode/2up (Olivetti PU-1828, PU-1840)
https://archive.org/details/PersonalComputerWorld1981-05/page/104/mode/2up (calculator printers)
**********************************************************************/

#include "emu.h"
#include "alphacom_vp42.h"

#include "cpu/m6502/m6500_1.h"
#include "machine/bitmap_printer.h"


namespace {


//**************************************************************************
//  TYPE DEFINITIONS
//**************************************************************************

// ======================> alphacom_vp42_device

class alphacom_vp42_device : public device_t, public device_cbm_iec_interface
{
public:
	// construction/destruction
	alphacom_vp42_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock);

public:
	DECLARE_INPUT_CHANGED_MEMBER(reset_printer);

protected:
	// device-level overrides
	virtual void device_start() override;
	virtual void device_reset_after_children() override;

	// optional information overrides
	virtual const tiny_rom_entry *device_rom_region() const override;
	virtual void device_add_mconfig(machine_config &config) override;
	virtual ioport_constructor device_input_ports() const override;

	// device_cbm_iec_interface overrides
	void cbm_iec_atn(int state) override;
	void cbm_iec_clk(int state) override;
	void cbm_iec_data(int state) override;
	void cbm_iec_reset(int state) override;


private:
	void pa_w(u8 data);
	u8 pa_r();
	u8 pb_r();
	void pc_w(u8 data);
	u8 pc_r();
	void pd_w(u8 data);
	u8 pd_r();

	required_device<m6500_1_device> m_mcu;
	required_device<bitmap_printer_device> m_bitmap_printer;
	required_ioport m_ioport_paper;
	required_ioport m_ioport_address;


	u16 m_shift1;  // 20 bit shift register (2 x DS3654 10 bit shift registers)
	u16 m_shift0;
	u8 m_pa = 0xff;  // don't quite understand why yet, but if you init m_pa to 0 it won't work
	u8 m_pc = 0;
	u8 m_pd = 0;

	u8 m_headpos = 0;
	emu_timer *m_cr_timer;
	u8 m_motor = 0;
	u8 m_timingpos = 0;
	u8 m_pf_stepper_index = 0;

	constexpr static u8 m_timingsize = 3 + 14 * 4 + 4 * 4; // 1(S) * 3 + 14(P) * 4 + 4(N) * 4
	constexpr static u8 m_timing[m_timingsize] =
	{
		0,4,0,
		0,0,0,0,
		2,0,1,0, 2,0,1,0, 2,0,1,0, 2,0,1,0, 2,0,1,0, 2,0,1,0, 2,0,1,0,
		0,0,0,0, 0,0,0,0,
		2,0,1,0, 2,0,1,0, 2,0,1,0, 2,0,1,0, 2,0,1,0, 2,0,1,0, 2,0,1,0,
		0,0,0,0
	};

	constexpr static u16 TICKTIMEUS = 1000;  // 6000, 12000 also works, makes printing slower

	constexpr static u8 m_headpos_to_offset_size = 29;
	constexpr static int m_headpos_to_offset[m_headpos_to_offset_size]=
	{13,13,12,11,10,9,8,7,6,5, 4, 3, 2, 1, 0,    0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13};
	//0  1  2  3  4 5 6 7 8 9 10 11 12 13 14    15 16 17 18 19 20 21 22 23 24 25 26 27 28
	// 14 pulses moving right to left (offset +13 and decreasing to 0)
	// 14 pulses moving left to right (offset 0 and increasing to +13)
	// 28 total pulses
	// 0 is a dummy position, when start pulse fires, m_headpos gets set to 0
	// m_headpos gets advanced to 1 upon the first pulse from the m_timing wheel


	//Standard drive table is 2,6,4,5,1,9,8,a

	constexpr static u8 m_stepper_table_size = 8;
	constexpr static u8 m_stepper_table[m_stepper_table_size] = {2, 6, 4, 5, 1, 9, 8, 0xa};


	u8 readtiming()
	{
		return bitswap<3>(BIT(~m_timing[m_timingpos], 0, 3), 1, 0, 2) << 4;
		// 0x10 is start signal
		// 0x20 is pulses
		// 0x40 is pulses
		// bne so it must have to be zero, so it can't be inverted
	}



	void drawpix(u16 data, u8 headnum)
	{
		for (u8 i = 0; i < 10; i++) // 5 bits of printhead data 0..4
		{
			if (BIT(data, i))
				m_bitmap_printer->pix(
								m_bitmap_printer->m_ypos + ((m_headpos <= m_headpos_to_offset_size / 2) ? 0 : 1),
								(((i)+1) * 14)+ m_headpos_to_offset[m_headpos] + (10 * headnum * 14)) = 0x000000;
		}
	}

	TIMER_CALLBACK_MEMBER(cr_tick)
	{
		if (m_motor) // motor on
		{
			m_timingpos++;
			m_timingpos %= m_timingsize;
			u8 cur = m_timing[m_timingpos];  // current m_timing value
			if (cur == 4)
			{
				// every cycle of the timing wheel shifts the paper up by two dot lines
				// so when the cycle resets, we will shift down by two dots
				// using the stepper motors is equivalent to:
				// m_bitmap_printer->m_ypos += 2;
				for (int i = 0; i < 2; i++)
				{
					m_bitmap_printer->update_pf_stepper(m_stepper_table[m_pf_stepper_index]);
					m_pf_stepper_index++;
					m_pf_stepper_index %= m_stepper_table_size;
					m_bitmap_printer->update_cr_stepper(1);  // wiggle the cr stepper to make the bitmap printer save the page
					m_bitmap_printer->update_cr_stepper(5);  // at the bottom
					m_bitmap_printer->update_cr_stepper(1);
					// set the headpos to avoid visible jumping
					m_bitmap_printer->setheadpos(m_headpos_to_offset[m_headpos], m_bitmap_printer->m_ypos);
				}
				m_headpos = 0;
			}
			else if (cur == 2 || cur == 1)
			{
				m_headpos++;
				m_headpos %= m_headpos_to_offset_size;
				m_bitmap_printer->setheadpos(m_headpos_to_offset[m_headpos], m_bitmap_printer->m_ypos);
			}
		}
		m_cr_timer->adjust(attotime::from_usec(TICKTIMEUS));
	}


};

#define DPI (70)
#define PAPER_WIDTH  (4.375 * DPI)   // 120 dpi * 8.5333 inches
#define PAPER_HEIGHT (11 * DPI)     // 72 dpi * 11 inches

//-------------------------------------------------
//  ROM( alphacom_vp42 )
//-------------------------------------------------

ROM_START( alphacom_vp42 )
	ROM_REGION( 0x800, "mcu", 0 )
	ROM_LOAD("alphacom_vp42_vic42_dump.bin", 0x0000, 0x800, CRC(ed05baa1) SHA1(7f62451c578f0ead0803559f1d718e171dd466dd))
ROM_END


//-------------------------------------------------
//  rom_region - device-specific ROM region
//-------------------------------------------------

const tiny_rom_entry *alphacom_vp42_device::device_rom_region() const
{
	return ROM_NAME( alphacom_vp42 );
}


//-------------------------------------------------
//  device_add_mconfig - add device configuration
//-------------------------------------------------

void alphacom_vp42_device::device_add_mconfig(machine_config &config)
{
	M6500_1(config, m_mcu, 2_MHz_XTAL); // MPS 6500/1
	m_mcu->pa_out_cb().set(FUNC(alphacom_vp42_device::pa_w));
	m_mcu->pa_in_cb().set(FUNC(alphacom_vp42_device::pa_r));

	m_mcu->pb_in_cb().set(FUNC(alphacom_vp42_device::pb_r));
//  m_mcu->pb_out_cb().set(FUNC(alphacom_vp42_device::pb_w));
	m_mcu->pc_out_cb().set(FUNC(alphacom_vp42_device::pc_w));
	m_mcu->pc_in_cb().set(FUNC(alphacom_vp42_device::pc_r));
	m_mcu->pd_in_cb().set(FUNC(alphacom_vp42_device::pd_r));
	m_mcu->pd_out_cb().set(FUNC(alphacom_vp42_device::pd_w));

	BITMAP_PRINTER(config, m_bitmap_printer, PAPER_WIDTH, PAPER_HEIGHT, DPI, DPI);
	m_bitmap_printer->set_pf_stepper_ratio(1, 1);
	m_bitmap_printer->set_cr_stepper_ratio(1, 6);
}


//-------------------------------------------------
//  INPUT_PORTS( alphacom_vp42 )
//-------------------------------------------------

static INPUT_PORTS_START( alphacom_vp42 )
	PORT_START("paper")
	PORT_BIT(0x01, IP_ACTIVE_LOW, IPT_KEYBOARD) PORT_NAME("Paper Advance") PORT_CODE(KEYCODE_0_PAD)

	PORT_START("RESET")
	PORT_BIT(0x01, IP_ACTIVE_LOW, IPT_KEYBOARD) PORT_NAME("Reset Printer") PORT_CODE(KEYCODE_7_PAD)
	PORT_CHANGED_MEMBER(DEVICE_SELF, FUNC(alphacom_vp42_device::reset_printer), 0)

	PORT_START("address")
	PORT_DIPNAME(0x1f, 0x1b, "Alphacom VP42 Address") PORT_DIPLOCATION("SW1:1,2,3,4,5")
	//> for i=31,0,-1 do print("PORT_DIPSETTING(0x"..string.format("%02x",i)..", "..'"'..31-i..'")') end
	PORT_DIPSETTING(0x1f, "0")
	PORT_DIPSETTING(0x1e, "1")
	PORT_DIPSETTING(0x1d, "2")
	PORT_DIPSETTING(0x1c, "3")
	PORT_DIPSETTING(0x1b, "4")
	PORT_DIPSETTING(0x1a, "5")
	PORT_DIPSETTING(0x19, "6")
	PORT_DIPSETTING(0x18, "7")
	PORT_DIPSETTING(0x17, "8")
	PORT_DIPSETTING(0x16, "9")
	PORT_DIPSETTING(0x15, "10")
	PORT_DIPSETTING(0x14, "11")
	PORT_DIPSETTING(0x13, "12")
	PORT_DIPSETTING(0x12, "13")
	PORT_DIPSETTING(0x11, "14")
	PORT_DIPSETTING(0x10, "15")
	PORT_DIPSETTING(0x0f, "16")
	PORT_DIPSETTING(0x0e, "17")
	PORT_DIPSETTING(0x0d, "18")
	PORT_DIPSETTING(0x0c, "19")
	PORT_DIPSETTING(0x0b, "20")
	PORT_DIPSETTING(0x0a, "21")
	PORT_DIPSETTING(0x09, "22")
	PORT_DIPSETTING(0x08, "23")
	PORT_DIPSETTING(0x07, "24")
	PORT_DIPSETTING(0x06, "25")
	PORT_DIPSETTING(0x05, "26")
	PORT_DIPSETTING(0x04, "27")
	PORT_DIPSETTING(0x03, "28")
	PORT_DIPSETTING(0x02, "29")
	PORT_DIPSETTING(0x01, "30")
	PORT_DIPNAME(0x40, 0x40, "Default Character Set") PORT_DIPLOCATION("SW1:7")
	PORT_DIPSETTING(0x40, "Upper/Lower")
	PORT_DIPSETTING(0x00, "VIC Graphics")
	PORT_DIPNAME(0x80, 0x80, "Default Pagination") PORT_DIPLOCATION("SW1:8")
	PORT_DIPSETTING(0x80, "On")
	PORT_DIPSETTING(0x00, "Off")
INPUT_PORTS_END

//-------------------------------------------------
//  input_ports - device-specific input ports
//-------------------------------------------------

ioport_constructor alphacom_vp42_device::device_input_ports() const
{
	return INPUT_PORTS_NAME( alphacom_vp42 );
}


INPUT_CHANGED_MEMBER(alphacom_vp42_device::reset_printer)
{
	if (newval)
	{
		m_mcu->pulse_input_line(INPUT_LINE_RESET, attotime::zero);  // reset cpu
	}
}

//**************************************************************************
//  LIVE DEVICE
//**************************************************************************

//-------------------------------------------------
//  alphacom_vp42_device - constructor
//-------------------------------------------------

alphacom_vp42_device::alphacom_vp42_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock)
	: device_t(mconfig, ALPHACOM_VP42, tag, owner, clock)
	, device_cbm_iec_interface(mconfig, *this)
	, m_mcu(*this, "mcu")
	, m_bitmap_printer(*this, "bitmap_printer")
	, m_ioport_paper(*this, "paper")
	, m_ioport_address(*this, "address")
{
}


//-------------------------------------------------
//  device_start - device-specific startup
//-------------------------------------------------

void alphacom_vp42_device::device_start()
{
	m_cr_timer = timer_alloc(FUNC(alphacom_vp42_device::cr_tick), this);
	m_cr_timer->adjust(attotime::from_usec(TICKTIMEUS));

	//save_item(NAME(m_pa));
}

//-------------------------------------------------
//  device_reset_after_children - device-specific startup
//-------------------------------------------------

void alphacom_vp42_device::device_reset_after_children()
{
};



//-------------------------------------------------
//  cbm_iec_atn -
//-------------------------------------------------

void alphacom_vp42_device::cbm_iec_atn(int state)
{

	printf("ATN  state=%x\n",state);
	if (!state && BIT(m_pa, 1))
	{
		m_pa &= 0xfd;
		m_mcu->pa_w(m_pa);
	}
	else if (state && !BIT(m_pa, 1))
	{
		m_pa |= 0x02;
		m_mcu->pa_w(m_pa);
	}

}


//-------------------------------------------------
//  cbm_iec_clk -
//-------------------------------------------------

void alphacom_vp42_device::cbm_iec_clk(int state)
{

	printf("IEC CLOCK state=%x\n",state);
	if (!state && BIT(m_pa, 0))
	{
		m_pa &= 0xfe;
		m_mcu->pa_w(m_pa);
	}
	else if (state && !BIT(m_pa, 0))
	{
		m_pa |= 0x01;
		m_mcu->pa_w(m_pa);
	}

}


//-------------------------------------------------
//  cbm_iec_data -
//-------------------------------------------------

void alphacom_vp42_device::cbm_iec_data(int state)
{

	printf("IEC DATA state=%x\n",state);
	if (!state && BIT(m_pa, 7))
	{
		m_pa &= 0x7f;
		m_mcu->pa_w(m_pa);
	}
	else if (state && !BIT(m_pa, 7))
	{
		m_pa |= 0x80;
		m_mcu->pa_w(m_pa);
	}

}


//-------------------------------------------------
//  cbm_iec_reset -
//-------------------------------------------------

void alphacom_vp42_device::cbm_iec_reset(int state)
{
	m_mcu->set_input_line(INPUT_LINE_RESET, state ? CLEAR_LINE : ASSERT_LINE);
}


//-------------------------------------------------
//  port_w - issue response on data line
//-------------------------------------------------

void alphacom_vp42_device::pa_w(u8 data)
{
	printf("PA WRITE data=%x\n",data);
	m_pa = data;
}

/*
    hw_port_a = 0x80            ;PORT A — IEC serial bus signals
                                ;  PA7: IEC DATA line   (directly active-low)
                                ;  PA6: IEC RESET line
                                ;  PA1: IEC ATN line    (directly active-low)
                                ;  PA0: IEC CLK line    (directly active-low)
                                ;  PA5-PA2: unused
*/

u8 alphacom_vp42_device::pa_r()
{
	return m_pa;
}



//-------------------------------------------------
//  select_r -
//-------------------------------------------------


/*
    hw_port_b = 0x81            ;PORT B — 8-position DIP switch (active-low)
                                ;  PB7: SW8 - Default pagination (1=on)
                                ;  PB6: SW7 - Default charset (1=uppercase)
                                ;  PB5: SW6 - Unused
                                ;  PB4-PB0: SW5-SW1 - IEC listen address
                                ;           (default: 00100 = address 4)
*/


u8 alphacom_vp42_device::pb_r() // pb
{
	return ~m_ioport_address->read();
}


//-------------------------------------------------
//  pen_w -
//-------------------------------------------------

/*
    hw_port_c = 0x82            ;PORT C — Shift register data/clock
                                ;  PC7: DS3654 #1 (left half) serial data in
                                ;  PC6: DS3654 #2 (right half) serial data in
                                ;  PC3: DS3654 #1 & #2 serial clock
                                ;  PC2: unknown (connected to something)
                                ;  PC1-PC0: active-low outputs (unused pins)
*/


void alphacom_vp42_device::pc_w(u8 data)
{
	// pc0 = enable shift registers output to printhead
	// pc3 = clock
	// pc6 = bit output to shift register 1
	// pc7 = bit output to shift register 2

	//printf("PC_W %x   %s     shift=%x %x\n", data, machine().describe_context().c_str(), m_shift1, m_shift0);

	if (BIT(data, 3) && !BIT(m_pc, 3))
	{
		 m_shift1 = ((m_shift1 << 1) | BIT(data, 6)) & 0x3ff;  // 10 bit shift register
		 m_shift0 = ((m_shift0 << 1) | BIT(data, 7)) & 0x3ff;
	}

	m_bus->data_w(this, BIT(data, 0));

	m_pc = data;

}


u8 alphacom_vp42_device::pc_r()
{
	return (m_pc);
}

/*
    hw_port_d = 0x83     ;PORT D — Motor control & timing
                         ;  PD7 input:  Paper Advance button
                         ;              (0=pressed, 1=not pressed)
                         ;  PD6 input:  PU1840 DT2 (dot timing 2)
                         ;  PD5 input:  PU1840 DT1 (dot timing 1)
                         ;  PD4 input:  PU1840 STLN (start-of-line)
                         ;  PD3 input:  tied to GND
                         ;  PD2 output: paper feed motor (via 2N3904)
                         ;  PD1 output: DS3654 output enable (/OE)
                         ;  PD0 output: 2N3904 (unknown function)
*/

void alphacom_vp42_device::pd_w(u8 data)
{
	//printf("PD_W %x   %s     shift=%x %x\n", data, machine().describe_context().c_str(), m_shift1, m_shift0);
	if (BIT(m_pd, 1) && !BIT(data, 1))  // bit 1 going low activates element
	{
		// printf("DRAW  %x %x   offset=%x   33=%x\n", m_shift0, m_shift1, m_headpos_to_offset[m_headpos], m_mcu->space(AS_PROGRAM).read_byte(0x33));
		drawpix(m_shift1, 1);
		drawpix(m_shift0, 0);
	}

	m_motor = !BIT(data, 2);

	m_pd = data;
}


u8 alphacom_vp42_device::pd_r()
{
	u8 retval =
		readtiming() |
		(m_pd & 0xf) |
		(m_ioport_paper->read() << 7);
	//printf("PD_R = %x    paper=%x\n",retval,m_ioport_paper->read() << 7 );
	return retval;
}

} // anonymous namespace

DEFINE_DEVICE_TYPE_PRIVATE(ALPHACOM_VP42, device_cbm_iec_interface, alphacom_vp42_device, "alphacom_vp42", "Alphacom VP42 40 Column Thermal Printer")

