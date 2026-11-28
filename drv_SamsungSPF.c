/* $Id: drv_SamsungSPF 975 2009-01-18 11:16:20Z michael $
   * $URL: https://ssl.bulix.org/svn/lcd4linux/trunk/drv_SamsungSPF.c $
   *
   * SamsungSPF lcd4linux driver
   *
   * Copyright (C) 2012 Sascha Plazar <sascha@plazar.de>
   * Copyright (C) 2005, 2006, 2007 The LCD4Linux Team <lcd4linux-devel@users.sourceforge.net>
   *
   * This driver is based on playusb.c created on Aug 2, 2010 by Andre Puschmann
   * which is in turn based on code from Grace Woo:
   *    http://web.media.mit.edu/~gracewoo/stuff/picframe
   *
   * This file is part of LCD4Linux.
   *
   * LCD4Linux is free software; you can redistribute it and/or modify
   * it under the terms of the GNU General Public License as published by
   * the Free Software Foundation; either version 2, or (at your option)
   * any later version.
   *
   * LCD4Linux is distributed in the hope that it will be useful,
   * but WITHOUT ANY WARRANTY; without even the implied warranty of
   * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   * GNU General Public License for more details.
   *
   * You should have received a copy of the GNU General Public License
   * along with this program; if not, write to the Free Software
   * Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
   *
   */

/*
   *
   * exported fuctions:
   *
   * struct DRIVER drv_SamsungSPF
   *
   */

#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <usb.h>
#include <jpeglib.h>

#include "debug.h"
#include "cfg.h"
#include "qprintf.h"
#include "timer.h"
#include "property.h"
#include "drv.h"

/* graphic display? */
#include "drv_generic_graphic.h"
#include "jpeg_mem_dest.h"

#define PADSIZE 0x10000 // 64kB
#define HEADERSIZE 12
#define TRAILERSIZE 2

// Drivername for verbose output
static char Name[] = "SamsungSPF";

struct SPFdev
{
	const char type[64];
	const int vendorID;
	struct
	{
		const int storageMode;
		const int monitorMode;
	} productID;
	const unsigned int xRes;
	const unsigned int yRes;
};

static struct SPFdev spfDevices[] =
{
	{
		.type = "SPF-AUTO",
		.vendorID = 0x04e8,
		.productID = {0xffff, 0xffff},
		.xRes = 1,
		.yRes = 1,
	},
	{
		.type = "SPF-72H",
		.vendorID = 0x04e8,
		.productID = {0x200a, 0x200b},
		.xRes = 800,
		.yRes = 480,
	},
	{
		.type = "SPF-75H",
		.vendorID = 0x04e8,
		.productID = {0x200e, 0x200f},
		.xRes = 800,
		.yRes = 480,
	},
	{
		.type = "SPF-76H",
		.vendorID = 0x04e8,
		.productID = {0x200e, 0x200f},
		.xRes = 800,
		.yRes = 480,
	},
	{
		.type = "SPF-83H",
		.vendorID = 0x04e8,
		.productID = {0x200c, 0x200d},
		.xRes = 800,
		.yRes = 600,
	},
	{
		.type = "SPF-83M",
		.vendorID = 0x04e8,
		.productID = {0x2005, 0x2006},
		.xRes = 800,
		.yRes = 600,
	},
	{
		.type = "SPF-85H",
		.vendorID = 0x04e8,
		.productID = {0x2012, 0x2013},
		.xRes = 800,
		.yRes = 600,
	},
	{
		.type = "SPF-85P",
		.vendorID = 0x04e8,
		.productID = {0x2016, 0x2017},
		.xRes = 800,
		.yRes = 600,
	},
	{
		.type = "SPF-86H",
		.vendorID = 0x04e8,
		.productID = {0x2012, 0x2013},
		.xRes = 800,
		.yRes = 600,
	},
	{
		.type = "SPF-86P",
		.vendorID = 0x04e8,
		.productID = {0x2016, 0x2017},
		.xRes = 800,
		.yRes = 600,
	},
	{
		.type = "SPF-87H",
		.vendorID = 0x04e8,
		.productID = {0x2025, 0x2026},
		.xRes = 800,
		.yRes = 480,
	},
	{
		.type = "SPF-87H-v2",
		.vendorID = 0x04e8,
		.productID = {0x2033, 0x2034},
		.xRes = 800,
		.yRes = 480,
	},
	{
		.type = "SPF-105P",
		.vendorID = 0x04e8,
		.productID = {0x201c, 0x201b},
		.xRes = 1024,
		.yRes = 600,
	},
	{
		.type = "SPF-107H",
		.vendorID = 0x04e8,
		.productID = {0x2027, 0x2028},
		.xRes = 1024,
		.yRes = 600,
	},
	{
		.type = "SPF-107H-v2",
		.vendorID = 0x04e8,
		.productID = {0x2035, 0x2036},
		.xRes = 1024,
		.yRes = 600,
	},
	{
		.type = "SPF-700T",
		.vendorID = 0x04e8,
		.productID = {0x204f, 0x2050},
		.xRes = 800,
		.yRes = 600,
	},
	{
		.type = "SPF-1000P",
		.vendorID = 0x04e8,
		.productID = {0x2039, 0x2040},
		.xRes = 1024,
		.yRes = 600,
	},
	{
		.type = "SPF-800P",
		.vendorID = 0x04e8,
		.productID = {0x2037, 0x2038},
		.xRes = 800,
		.yRes = 480,
	},
};

static int numFrames = sizeof(spfDevices) / sizeof(spfDevices[0]);

static struct usb_device *myDev;
static usb_dev_handle *myDevHandle;
static struct SPFdev *myFrame;

/* scale factor of the 6x8 font for the goodbye message (1 = 6x8, 4 = 24x32, ...) */
static int goodbyeScale = 4;

/*
 * Brightness of the frame's backlight
 * -----------------------------------
 *
 * In mini monitor mode every image goes to the frame as one bulk transfer:
 * a header of 12 bytes, the JPEG, a trailer, padded with zeros.
 *
 *   byte 0..1   0xa5 0x5a   magic
 *   byte 2      0x18        (left as it always was in this driver)
 *   byte 3      type        0x04 = image
 *                           0x05 = image that carries a new brightness
 *   byte 4..7   length      header + JPEG + trailer, little endian
 *   byte 8      brightness  0..100
 *   byte 9..11  0
 *
 * There is no command of its own for the brightness and no public
 * documentation. This was read from Samsung's Frame Manager for Windows
 * (sam_controller.exe of version 2.00, the one for SPF-87H and SPF-107H):
 * it keeps the value of its tray slider (100 - position of the slider) in
 * byte 8 of every header and sends the first image after a change of the
 * slider with type 0x05 instead of 0x04. This driver used to send a fixed
 * 0x48 (72) in byte 8, always with type 0x04.
 *
 * Confirmed on a frame:
 * - the frame takes the value; its own settings menu shows it as
 *   'Brightness' afterwards, so it is the same setting as in that menu
 * - 0 is the lowest step of the backlight, not off: the picture is dimmed
 *   all the way down but still visible
 *
 * What this driver does with it:
 * - 'Backlight' in the display section is 0 (darkest) .. BACKLIGHT_MAX
 *   (brightest), the scale of neutrino's /tmp/lcd/brightness, and is sent
 *   as level * 10:
 *
 *     Display SPF {
 *         Driver    'SamsungSPF'
 *         Model     'SPF-Auto'
 *         Backlight 7
 *     }
 *
 *   The entry is an expression that is evaluated with every update of the
 *   display. So instead of a fixed level it can follow a file while
 *   lcd4linux runs, as neutrino's images do it:
 *
 *         Backlight file::readline('/tmp/lcd/brightness', 1)
 *
 *   Without the entry, or if the expression yields an empty string (the file
 *   is missing), the level is BACKLIGHT_MAX.
 * - A new level marks the next image with type 0x05, and so does the start,
 *   because the frame comes up with the brightness of its own menu. If the
 *   picture has not changed, it is sent again for that.
 * - An image of type 0x05 is followed by the same image with type 0x04.
 *   That is a precaution for frames that might take the brightness from
 *   such an image but not show it; the Frame Manager needs nothing like it,
 *   since it sends images all the time.
 *
 * 'Dimming' 'software' is for frames that do not take the value: the
 * header stays as it was (type 0x04, 0x48 in byte 8) and the image itself
 * is darkened by a lookup table right before it is compressed. There level
 * 0 is black, and the goodbye message is sent undimmed to stay readable.
 * The default is 'hardware'.
 */
#define BACKLIGHT_MAX 10

#define HEADER_TYPE 3		/* header byte: type of the frame */
#define HEADER_BRIGHTNESS 8	/* header byte: brightness 0..100 */
#define TYPE_IMAGE 0x04
#define TYPE_IMAGE_BRIGHTNESS 0x05

static int softDim = 0;		/* darken the image instead of the backlight */
static int backlightSend = 0;	/* mark the next image as carrying a new brightness */
static PROPERTY backlightProp;
static int backlight = BACKLIGHT_MAX;
static unsigned char dimLut[256];

typedef struct
{
	unsigned char R, G, B;
} RGB;

static struct
{
	RGB *buf;
	int dirty;
	int fbsize;
} image;

static struct
{
	unsigned char *buf;
	unsigned long int size;
} jpegImage;


/****************************************/
/***  hardware dependant functions    ***/
/****************************************/


/* please note that in-memory compression doesn't work satisfactory */
static int convert2JPG()
{
	struct jpeg_compress_struct cinfo;
	struct jpeg_error_mgr jerr;
	int row_stride;		/* physical row width in buffer */
	JSAMPROW row_pointer[1];	/* pointer to a single row */
	unsigned char *dimRow = NULL;	/* dimmed copy of a single row */
	unsigned int i;

	if (softDim && backlight < BACKLIGHT_MAX)
	{
		dimRow = malloc(myFrame->xRes * sizeof(RGB));
		if (dimRow == NULL)
			error("%s: Not enough free memory, image is not dimmed.", Name);
	}

	/* Initialize compression frame */
	cinfo.err = jpeg_std_error(&jerr);
	jpeg_create_compress(&cinfo);
	jpeg_mem_dest(&cinfo, &jpegImage.buf, &jpegImage.size);

	cinfo.image_width = myFrame->xRes;
	cinfo.image_height = myFrame->yRes;
	cinfo.input_components = sizeof(RGB);
	cinfo.in_color_space = JCS_RGB;

	/* call some jpeg helpers */
	jpeg_set_defaults(&cinfo);
	jpeg_set_quality(&cinfo, 100, 1);	/*set the quality [0..100]  */
	jpeg_start_compress(&cinfo, 1);

	row_stride = cinfo.image_width;

	/* Convert line by line */
	while (cinfo.next_scanline < cinfo.image_height)
	{
		row_pointer[0] = (JSAMPROW) (image.buf + (cinfo.next_scanline * row_stride));
		if (dimRow)
		{
			/* image.buf stays untouched, so the level can change at any time */
			for (i = 0; i < row_stride * sizeof(RGB); i++)
				dimRow[i] = dimLut[row_pointer[0][i]];
			row_pointer[0] = (JSAMPROW) dimRow;
		}
		jpeg_write_scanlines(&cinfo, row_pointer, 1);
	}

	/* Finish compression and free internal memory */
	jpeg_finish_compress(&cinfo);
	jpeg_destroy_compress(&cinfo);

	free(dimRow);

	return 0;
}


/* set brightness (0 = black ... BACKLIGHT_MAX = not dimmed) */
static void drv_SamsungSPF_backlight(int level)
{
	int i;

	if (level < 0)
		level = 0;
	if (level > BACKLIGHT_MAX)
		level = BACKLIGHT_MAX;

	if (level == backlight)
		return;

	info("%s: backlight %d -> %d", Name, backlight, level);
	backlight = level;

	for (i = 0; i < 256; i++)
		dimLut[i] = (i * backlight + BACKLIGHT_MAX / 2) / BACKLIGHT_MAX;

	if (!softDim)
		backlightSend = 1;

	/* force retransmission of the unchanged framebuffer */
	image.dirty = 1;
}


/* evaluate the 'Backlight' expression and apply its value */
static void drv_SamsungSPF_backlight_eval(void)
{
	char *s;

	if (!property_valid(&backlightProp))
		return;

	property_eval(&backlightProp);

	/* an empty result (e.g. file::readline() of a missing file) must not
	   turn the display black */
	s = P2S(&backlightProp);
	if (s == NULL || *s == '\0')
		drv_SamsungSPF_backlight(BACKLIGHT_MAX);
	else
		drv_SamsungSPF_backlight((int) P2N(&backlightProp));
}


// Find specific Samsung device
static void drv_SamsungSPF_find()
{
	info("%s: Searching SPF.", Name);

	/* open USB device */
	struct usb_bus *bus;
	struct usb_device *dev;
	int i;

	usb_init();
	usb_find_busses();
	usb_find_devices();

	for (bus = usb_busses; bus; bus = bus->next)
	{
		for (dev = bus->devices; dev; dev = dev->next)
		{
			if (dev->descriptor.idVendor == myFrame->vendorID)
			{
				if (myFrame->productID.storageMode == 0xFFFF)
				{
					for (i = 0; i < numFrames; i++)
					{
						if (dev->descriptor.idProduct == spfDevices[i].productID.storageMode)
						{

							info("Samsung photoframe in Mass Storage mode found.");
							myFrame = &spfDevices[i];
							info("%s: Autodetect model %s.", Name, spfDevices[i].type);
							myDev = dev;

							return;
						}
						else if (dev->descriptor.idProduct == spfDevices[i].productID.monitorMode)
						{

							info("Samsung photoframe in Custom Product mode found.");
							myFrame = &spfDevices[i];
							info("%s: Autodetect model %s.", Name, spfDevices[i].type);
							myDev = dev;

							return;
						}
					}
				}
				else
				{
					if (dev->descriptor.idProduct == myFrame->productID.storageMode)
					{

						info("Samsung photoframe in Mass Storage mode found.");
						myDev = dev;

						return;
					}
					else if (dev->descriptor.idProduct == myFrame->productID.monitorMode)
					{

						info("Samsung photoframe in Custom Product mode found.");
						myDev = dev;

						return;
					}
				}
			}
		}
	}

	myDev = 0;
}


static int drv_SamsungSPF_open()
{
	if (!myDev)
	{
		error("%s: No device specified!", Name);
		return -1;
	}

	int res = -1;
	int i;
	char buf[256];

	if (myDev->descriptor.idProduct == myFrame->productID.storageMode)
	{
		info("%s: Opening device and switching to monitor mode", Name);

		myDevHandle = usb_open(myDev);
		if (!myDevHandle)
		{
			error("%s: Could not open device in storage mode!", Name);
			return -1;
		}

		strcpy(buf, "** no string **");
		res = usb_get_string_simple(myDevHandle, myDev->descriptor.iManufacturer, buf, sizeof(buf));
		debug("usb_get_string_simple => %d, %s", res, buf);

		memset(buf, 0, sizeof(buf));

		res = usb_control_msg(myDevHandle, USB_TYPE_STANDARD | USB_ENDPOINT_IN,
		                      USB_REQ_GET_DESCRIPTOR, 0xfe, 0xfe, buf, 0xfe, 1000);
		usb_close(myDevHandle);
		myDevHandle = NULL;

		/* the frame re-enumerates after switching, give it some time */
		for (i = 0; i < 10; i++)
		{
			sleep(1);
			drv_SamsungSPF_find();
			if (myDev && myDev->descriptor.idProduct == myFrame->productID.monitorMode)
				break;
		}
	}
	else
		info("%s: No device in storage mode found", Name);

	if (!myDev)
	{
		error("%s: Device disappeared while switching to monitor mode!", Name);
		return -1;
	}

	if (myDev->descriptor.idProduct == myFrame->productID.storageMode)
	{
		error("%s: Was not able to switch to monitor mode!", Name);
		return -1;
	}

	if (myDev->descriptor.idProduct == myFrame->productID.monitorMode)
	{
		info("%s: Device '%s' is now in monitor mode.", Name, myFrame->type);
		myDevHandle = usb_open(myDev);
		if (!myDevHandle)
		{
			error("%s: Could not open device in monitor mode!", Name);
			return -1;
		}
		return 0;
	}

	error("Unknown error: usb_control_msg() = %d", res);
	return -1;
}


/* dummy function that sends something to the display */
static int drv_SamsungSPF_send(char *data, unsigned int datalen)
{
	char header[HEADERSIZE]   = { 0xa5, 0x5a, 0x18, TYPE_IMAGE,
	                              0xff, 0xff, 0xff, 0xff,
	                              0x48, 0x00, 0x00, 0x00 };
	int withBrightness = 0;

	if (!softDim)
	{
		/* the brightness goes with every image; the frame is told to
		   take it by the type of the first image after a change */
		header[HEADER_BRIGHTNESS] = backlight * 100 / BACKLIGHT_MAX;
		if (backlightSend)
		{
			header[HEADER_TYPE] = TYPE_IMAGE_BRIGHTNESS;
			withBrightness = 1;
		}
	}
	char trailer[TRAILERSIZE] = { 0xff, 0x00 };

	int usb_timeout = 1000;
	int usb_endpoint = 0x2;
	int ret;

	unsigned int rawlen = HEADERSIZE + datalen + TRAILERSIZE;
	unsigned int padlen = (PADSIZE - (rawlen % PADSIZE)) % PADSIZE;
	unsigned int buflen = rawlen+padlen;

	debug("calculated full bytes_to_send:: %x (padded to %x)", rawlen, buflen);

	// real size into header
	memcpy(header + 4, &rawlen, 4);

	char *buffer;
	buffer = malloc(buflen);
	if (buffer != NULL)
	{
		memcpy(buffer                                     , header , HEADERSIZE);
		memcpy(buffer + HEADERSIZE                        , data   , datalen);
		memcpy(buffer + HEADERSIZE + datalen              , trailer, TRAILERSIZE);
		memset(buffer + HEADERSIZE + datalen + TRAILERSIZE, 0x00   , padlen);
		if ((ret = usb_bulk_write(myDevHandle, usb_endpoint, buffer, buflen, usb_timeout)) < 0)
		{
			error("%s: Error occurred while writing data to device.", Name);
			error("%s: usb_bulk_write returned: %d", Name, ret);
			free(buffer);
			return -1;
		}
		else
		{
			free(buffer);
		}
	}
	else
	{
		error("%s: Not enough free memory.", Name);
		return -1;
	}

	if (withBrightness)
	{
		/* sent; follow up with the same image as a plain one, in case
		   a frame does not show an image of this type */
		backlightSend = 0;
		image.dirty = 1;
	}

	/* Keep SPF87h and friends in MiniMonitorMode */
	char bytes[]= {0x09,0x04};

	if ((ret = usb_control_msg(myDevHandle, 0xc0, 0x01, 0x0000, 0x0000, bytes, 0x02, usb_timeout)) < 0)
	{
		error("%s: Error occurred while sending control_msg to device.", Name);
		error("%s: usb_control_msg returned: %d", Name, ret);
	};

	return 0;
}


/* for graphic displays only */
static void drv_SamsungSPF_blit(const int row, const int col, const int height, const int width)
{
	int r, c;

	for (r = row; r < row + height; r++)
	{
		for (c = col; c < col + width; c++)
		{
			RGB p1 = image.buf[r * myFrame->xRes + c];
			RGBA p2 = drv_generic_graphic_rgb(r, c);
			if (p1.R != p2.R || p1.G != p2.G || p1.B != p2.B)
			{
				image.buf[r * myFrame->xRes + c].R = p2.R;
				image.buf[r * myFrame->xRes + c].G = p2.G;
				image.buf[r * myFrame->xRes + c].B = p2.B;
				image.dirty = 1;
			}
		}
	}
}


/* compress and transmit the image if something has changed */
static void drv_SamsungSPF_flush(void)
{
	if (image.dirty)
	{
		debug("FB dirty, writing jpeg...");
		/* Clean dirty bit first: sending may ask for the image once more */
		image.dirty = 0;
		convert2JPG();

		/* Sent image to display */
		if ((drv_SamsungSPF_send((char *) jpegImage.buf, jpegImage.size)) != 0)
		{
			error("%s: Error occurred while sending jpeg image to device.", Name);
		}

		/* Free JPEG buffer since a new is allocated each time an image is
		   compressed */
		if (jpegImage.size)
			free(jpegImage.buf);
		jpegImage.size = 0;
	}
}


static void drv_SamsungSPF_timer( __attribute__ ((unused))
                                  void *notused)
{
	/* the backlight value is an expression; re-evaluate it with every
	   update, so a change takes effect without restarting lcd4linux */
	drv_SamsungSPF_backlight_eval();

	drv_SamsungSPF_flush();
}


/* start graphic display */
static int drv_SamsungSPF_start(const char *section)
{
	int timerInterval = 1000;
	char *s;

	cfg_number(section, "update", timerInterval, 0, -1, &timerInterval);
	debug("Updating display every %dms", timerInterval);

	cfg_number(section, "GoodbyeScale", goodbyeScale, 1, 20, &goodbyeScale);
	debug("Goodbye font %dx%d", 6 * goodbyeScale, 8 * goodbyeScale);

	DROWS = myFrame->yRes;
	DCOLS = myFrame->xRes;
	info("%s: Using SPF with %dx%d pixels.", Name, DCOLS, DROWS);

	s = cfg_get(section, "Font", "6x8");
	if (s == NULL || *s == '\0')
	{
		error("%s: no '%s.Font' entry from %s", Name, section, cfg_source());
		return -1;
	}

	XRES = -1;
	YRES = -1;
	if (sscanf(s, "%dx%d", &XRES, &YRES) != 2 || XRES < 1 || YRES < 1)
	{
		error("%s: bad Font '%s' from %s", Name, s, cfg_source());
		return -1;
	}

	if (XRES < 6 || YRES < 8)
	{
		error("%s: bad Font '%s' from %s (must be at least 6x8)", Name, s, cfg_source());
		free(s);
		return -1;
	}
	free(s);

	/* Allocate framebuffer */
	image.fbsize = myFrame->xRes * myFrame->yRes * sizeof(RGB);
	image.buf = malloc(image.fbsize);
	if (image.buf == NULL)
	{
		error("%s: Not enough free memory for framebuffer.", Name);
		return -1;
	}
	/* black, as the DPF driver starts: a pixel no widget ever draws keeps
	   this colour, and a layout without a full-size background would
	   otherwise show grey wherever it leaves the panel empty */
	memset(image.buf, 0, image.fbsize);

	image.dirty = 0;

	/* JPEG buffer is allocated by jpeglib */
	jpegImage.buf = 0;
	jpegImage.size = 0;

	/* regularly transmit the image */
	timer_add(drv_SamsungSPF_timer, NULL, timerInterval, 0);

	return 0;
}



/****************************************/
/***        exported functions        ***/
/****************************************/


/* list models */
int drv_SamsungSPF_list(void)
{
	int i;

	printf("SamsungSPF driver, supported models [");
	for (i = 0; i < numFrames; i++)
	{
		printf("%s", spfDevices[i].type);
		if (i < numFrames - 1)
			printf(", ");
	}
	printf("]\n");

	return 0;
}


/* initialize driver & display */
/* use this function for a graphic display */
int drv_SamsungSPF_init(const char *section, const int quiet)
{
	info("%s: Initializing SPF.", Name);

	char *s;
	int i;

	myDev = 0;
	myFrame = 0;

	// Look for model entry in config
	s = cfg_get(section, "Model", NULL);
	if (s == NULL || *s == '\0')
	{
		drv_SamsungSPF_list();
		error("%s: no '%s.Model' entry from %s", Name, section, cfg_source());
		free(s);
		return -1;
	}
	// Look for specified device
	for (i = 0; i < numFrames; i++)
	{
		if (strcasecmp(s, spfDevices[i].type) == 0)
		{
			myFrame = &spfDevices[i];
			info("%s: Configured for model %s.", Name, spfDevices[i].type);
			break;
		}
	}

	if (!myFrame)
	{
		drv_SamsungSPF_list();
		error("%s: unknown model '%s'!", Name, s);
		free(s);
		return -1;
	}

	free(s);

	i = 0;

	/* try to open USB device */
	drv_SamsungSPF_find();

	while (!myDev && i < 4)   // no endless loop waiting for SPF
	{
		i++;
		sleep(5);
		drv_SamsungSPF_find();
	}

	if (!myDev)
	{
		error("%s: No Samsung '%s' found!", Name, myFrame->type);
		return -1;
	}

	/* open display and switch to monitor mode if necessary */
	if (drv_SamsungSPF_open() == -1)
		return -1;

	int ret;

	/* real worker functions */
	drv_generic_graphic_real_blit = drv_SamsungSPF_blit;

	/* start display */
	if ((ret = drv_SamsungSPF_start(section)) != 0)
		return ret;

	/* initialize generic graphic driver */
	if ((ret = drv_generic_graphic_init(section, Name)) != 0)
		return ret;

	/* backlight value (0 = black ... 10 = not dimmed), may be an expression */
	/* must not be loaded any earlier: a compiled expression points into the
	   evaluator's function table, which is reallocated and resorted by the
	   AddFunction() calls of drv_generic_graphic_init() */
	s = cfg_get(section, "Dimming", "hardware");
	softDim = (s != NULL && strcasecmp(s, "software") == 0);
	if (s != NULL && !softDim && strcasecmp(s, "hardware") != 0)
		error("%s: unknown '%s.Dimming' entry '%s' from %s, using 'hardware'", Name, section, s, cfg_source());
	free(s);
	info("%s: dimming by %s", Name, softDim ? "darkening the image" : "the backlight of the frame");

	property_load(section, "Backlight", "10", &backlightProp);
	drv_SamsungSPF_backlight_eval();
	/* the frame starts with a brightness of its own: set ours with the first image */
	if (!softDim)
		backlightSend = 1;
	image.dirty = 0;

	if (!quiet)
	{
		char buffer[40];
		qprintf(buffer, sizeof(buffer), "%s %dx%d", Name, DCOLS, DROWS);
		if (drv_generic_graphic_greet(buffer, NULL))
		{
			sleep(3);
			drv_generic_graphic_clear();
		}
	}

	return 0;
}


/* close driver & display */
/* use this function for a graphic display */
int drv_SamsungSPF_quit(const int quiet)
{

	info("%s: shutting down.", Name);

	/* clear display */
	drv_generic_graphic_clear();

	/* say goodbye... */
	/* read goodbye message from /tmp/lcd/goodbye (same as DPF driver) */
	char line1[80];
	FILE *fp;

	fp = fopen("/tmp/lcd/goodbye", "r");
	if (!fp)
	{
		debug("couldn't open file '/tmp/lcd/goodbye'");
		if (!quiet)
		{
			drv_generic_graphic_greet_center("goodbye!", NULL, goodbyeScale);
		}
	}
	else
	{
		if (fgets(line1, sizeof(line1), fp) != NULL)
		{
			line1[strcspn(line1, "\r\n")] = '\0';
		}
		else
		{
			debug("'/tmp/lcd/goodbye' seems empty");
			line1[0] = '\0';
		}
		fclose(fp);

		/* remove the file */
		debug("removing '/tmp/lcd/goodbye'");
		unlink("/tmp/lcd/goodbye");

		drv_generic_graphic_greet_center(NULL, line1, goodbyeScale);
	}

	/* the timer won't run anymore, so flush the last image now */
	/* a darkened image would hide the goodbye message; the backlight stays as it is */
	if (softDim)
		drv_SamsungSPF_backlight(BACKLIGHT_MAX);
	drv_SamsungSPF_flush();
	/* the plain copy of an image that carried a new brightness */
	drv_SamsungSPF_flush();

	drv_generic_graphic_quit();

	debug("closing connection");
	printf("%s: Closing driver...\n", Name);
	if (myDevHandle)
		usb_close(myDevHandle);	/* frees myDevHandle */
	myDevHandle = NULL;
	myDev = NULL;	/* owned by libusb, must not be freed */

	free(image.buf);
	image.buf = NULL;

	property_free(&backlightProp);

	return (0);
}


/* use this one for a graphic display */
DRIVER drv_SamsungSPF =
{
	.name = Name,
	.list = drv_SamsungSPF_list,
	.init = drv_SamsungSPF_init,
	.quit = drv_SamsungSPF_quit,
};
