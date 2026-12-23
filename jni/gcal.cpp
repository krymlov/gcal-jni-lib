// gcalc.cpp : Defines the entry point for the console application.

#include "ttimezone.h"
#include "math.h"
#include "astro.h"
#include "avc.h"

#include <stdio.h>
#include "platform.h"
#include "ctype.h"
#include "stdlib.h"
#include "time.h"
#include "limits.h"

#include "gcal.h"

#pragma GCC diagnostic ignored "-Wwrite-strings"

extern int g_BhanuMode;
int AvcComboMasaToMasa(int);
int SetSankrantiType(int);
const char* WriteXML_AppDay(TResultApp &app);

Boolean GCalApp_InitInstance()
{	
	InitGlobalStrings();
	g_BhanuMode = 0;
	return true;
}

int htoi(char s) {
	if (isdigit(s)) return int(s - '0');
	if (s >= 'a' && s <= 'f') return int(s - 'a' + 10);
	if (s >= 'A' && s <= 'F') return int(s - 'A' + 10);
	return 0;
}

// Decodes '+' and %XX in place; a '%' without two hexadecimal digits after it stays as it is.
void DecodeQueryArgument(char * in_p) {
	char * p = in_p;
	char * d = in_p;

	while (*p) {
		if (*p == '%' && isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2])) {
			*d = char(htoi(p[1]) * 16 + htoi(p[2]));
			p += 2;
		} else if (*p == '+') {
			*d = ' ';
		} else {
			*d = *p;
		}

		p++;
		d++;
	}
	*d = 0;
}

// atoi() with a defined answer for the numbers that do not fit int: the nearest int
int ArgToInt(const char * str) {
	long n = strtol(str, NULL, 10);
	if (n > INT_MAX) return INT_MAX;
	if (n < INT_MIN) return INT_MIN;
	return int(n);
}

// What the calculation can take. The tables of the Sun end with the year 3999, and most of the
// loops and indexes below rely on these limits; a query beyond them has no answer (NULL).
#define GCAL_MAX_YEAR 3999
#define GCAL_MAX_CALENDAR_DAYS 3660     // ten years, about 2 MB of XML
#define GCAL_MAX_SANKRANTI_DAYS 36600   // a hundred years
#define GCAL_MAX_GTITHI_YEARS 500       // a few seconds

static bool InRange(double value, double from, double to) {
	return value >= from && value <= to;    // false for NaN
}

// The day and the month 0 are the first ones, the month 13 is January of the next year and
// a day after the end of its month goes on into the next month (31 Feb is 2 or 3 Mar).
static void NormalizeQueryDate(VCTIME &vc) {
	if (vc.day < 1) vc.day = 1;
	if (vc.month < 1) vc.month = 1;
	if (vc.month > 12) {
		vc.month -= 12;
		vc.year++;
	}
	int nMaxDays = GetMonthMaxDays(vc.year, vc.month);
	if (vc.day > nMaxDays) {
		vc.day -= nMaxDays;
		vc.month++;    // never December, it has 31 days
	}
}

double EarthPosToDouble(const char * str) {
	double l = 0.0;
	double sig = 1.0;
	double coma = 10.0;
	bool after_coma = false;
	bool is_deg = false;
	const char * s = str;

	while(*s)
	{
		switch(*s)
		{
		case '0': case '1':
		case '2': case '3': case '4': case '5':
		case '6': case '7': case '8': case '9':
			if (after_coma)
			{
				if (is_deg)
				{
					l += (*s - '0') * 5.0 / (coma * 3.0);
				}
				else
				{
					l += (*s - '0') / coma;
				}
				coma *= 10.0;
			}
			else
			{
				l = l*10.0 + (*s - '0');
			}
			break;
		case 'n': case 'N':
			after_coma = true;
			is_deg = true;
			sig = 1.0;
			break;
		case 's': case 'S':
			after_coma = true;
			is_deg = true;
			sig = -1.0;
			break;
		case 'e': case 'E':
			after_coma = true;
			is_deg = true;
			sig = 1.0;
			break;
		case 'w': case 'W':
			after_coma = true;
			is_deg = true;
			sig = -1.0;
			break;
		case '.':
			after_coma = true;
			is_deg = false;
			break;
		case '-':
			sig = -1.0;
			break;
		case '+':
			sig = 1.0;
			break;
		default:
			break;
		}
		s++;
	}

	return l * sig;
}

double EarthPosToDouble2(const char *str) {
	double l = 0.0;
	double sig = 1.0;
	double coma = 10.0;
	bool after_coma = false;
	bool is_deg = false;
	const char * s = str;

	while (*s) {
		switch (*s) {
		case '0':
		case '1':
		case '2':
		case '3':
		case '4':
		case '5':
		case '6':
		case '7':
		case '8':
		case '9':
			if (after_coma) {
				if (is_deg) {
					l += (*s - '0') * 5.0 / (coma * 3.0);
				} else {
					l += (*s - '0') / coma;
				}
				coma *= 10.0;
			} else {
				l = l * 10.0 + (*s - '0');
			}
			break;
		case 'e':
		case 'E':
		case 'n':
		case 'N':
			after_coma = true;
			is_deg = true;
			sig = 1.0;
			break;
		case 'w':
		case 'W':
		case 's':
		case 'S':
			after_coma = true;
			is_deg = true;
			sig = -1.0;
			break;
		default:
			break;
		}
		s++;
	}

	return l * sig;
}

char * szArgQuery;
char * szArgLat;
char * szArgLon;
char * szArgTz;
char * szArgName;
char * szArgYear;
char * szArgMonth;
char * szArgDay;
char * szArgHour;
char * szArgMin;
char * szArgCount;

int file_length(FILE *f) {
	int pos;
	int end;

	pos = ftell(f);
	fseek(f, 0, SEEK_END);
	end = ftell(f);
	fseek(f, pos, SEEK_SET);

	return end;
}

// szQuery is the caller's own copy of the query: it is cut into arguments and decoded in place
static const char* AnalyzeQuery(char *szQuery) {
	GCalApp_InitInstance();
	// Which day a sankranti is attributed to. 2 - it moves to the next day when it happens
	// after local noon - is the built-in default (gSanType in avc.cpp). Reset on every call
	// so a "san" argument in one query cannot leak into the next: the state is global and the
	// library is used from a single thread, one query at a time.
	SetSankrantiType(2);

	CLocation loc;
	VCTIME vc;
	int nCount = 1;
	int gy, gm, gp, gt, tye;
	EARTHDATA earth;

	gy = 500;
	gm = 1;
	gp = 0;
	gt = 1;
	tye = 0;

	vc.Today();
	vc.shour = 0.0;
	szArgQuery = "";
	szArgLat = "";
	szArgLon = "";
	szArgTz = "";
	szArgName = "";
	szArgYear = "";
	szArgMonth = "";
	szArgDay = "";
	szArgHour = "";
	szArgMin = "";
	szArgCount = "";

	if (strlen(szQuery) < 5) goto lblInvalidQS;

	for (char * next = szQuery; next != NULL; ) {
		// name=value; without '=' the value is the name itself, with several it follows the last
		char * name = next;
		char * value = next;
		char * p;

		next = strchr(name, '&');
		if (next != NULL) *next++ = 0;
		p = strrchr(name, '=');
		if (p != NULL) {
			value = p + 1;
			*strchr(name, '=') = 0;
		}

		DecodeQueryArgument(value);
		if (strcmp(name, "la") == 0) {
			szArgLat = value;
			loc.m_fLatitude = EarthPosToDouble(szArgLat);
		} else if (strcmp(name, "q") == 0) {
			szArgQuery = value;
		} else if (strcmp(name, "lo") == 0) {
			szArgLon = value;
			loc.m_fLongitude = EarthPosToDouble(szArgLon);
		} else if (strcmp(name, "lt") == 0) {
			szArgTz = value;
			loc.m_fTimezone = EarthPosToDouble(szArgTz);
		} else if (strcmp(name, "lc") == 0) {
			szArgName = value;
			loc.m_strCity = szArgName;
		} else if (strcmp(name, "ty") == 0) {
			szArgYear = value;
			vc.year = ArgToInt(szArgYear);
		} else if (strcmp(name, "tye") == 0) {
			tye = ArgToInt(value);
		} else if (strcmp(name, "tm") == 0) {
			szArgMonth = value;
			vc.month = ArgToInt(szArgMonth);
		} else if (strcmp(name, "td") == 0) {
			szArgDay = value;
			vc.day = ArgToInt(szArgDay);
		} else if (strcmp(name, "th") == 0) {
			szArgHour = value;
			vc.shour += ArgToInt(szArgHour) / 24.0;
		} else if (strcmp(name, "tmin") == 0) {
			szArgMin = value;
			vc.shour += ArgToInt(szArgMin) / 1440.0;
		} else if (strcmp(name, "tc") == 0) {
			szArgCount = value;
			nCount = ArgToInt(szArgCount);
		} else if (strcmp(name, "gy") == 0) {
			gy = ArgToInt(value);
		} else if (strcmp(name, "gm") == 0) {
			gm = ArgToInt(value);
		} else if (strcmp(name, "gp") == 0) {
			gp = ArgToInt(value);
		} else if (strcmp(name, "gt") == 0) {
			gt = ArgToInt(value);
		} else if (strcmp(name, "san") == 0) {
			// which day a sankranti belongs to:
			//   0 the day it happens on   (what most other programs report)
			//   1 the previous day if it happens before sunrise
			//   2 the next day if it happens after local noon   (the built-in default)
			//   3 the next day if it happens after sunset
			int san = ArgToInt(value);
			if (san >= 0 && san <= 3) SetSankrantiType(san);
		} else if (strcmp(name, "dst") == 0) {
			unsigned int a[10];
			int curra = 0;
			int i;
			for (i = 0; i < 10; i++) {
				a[i] = 0;
			}
			for (i = 0; curra < 10 && value[i] != 0; i++) {
				if (value[i] == 'x') curra++;
				else if (value[i] >= '0' && value[i] <= '9') a[curra] = 10 * a[curra] + (value[i] - '0');
			}
			loc.m_nDST = a[0];
			loc.m_nDST = (loc.m_nDST << 6) | a[1];
			loc.m_nDST = (loc.m_nDST << 2) | a[2];
			loc.m_nDST = (loc.m_nDST << 4) | a[3];
			loc.m_nDST = (loc.m_nDST << 4) | a[4];
			loc.m_nDST = (loc.m_nDST << 6) | a[5];
			loc.m_nDST = (loc.m_nDST << 2) | a[6];
			loc.m_nDST = (loc.m_nDST << 4) | a[7];
		}
	}

	if (!InRange(vc.year, -GCAL_MAX_YEAR, GCAL_MAX_YEAR) || !InRange(vc.month, 0, 13)
		|| !InRange(vc.day, 0, 31) || !InRange(vc.shour, 0.0, 1.0 + 1.0 / 24.0)
		|| !InRange(tye, -GCAL_MAX_YEAR, GCAL_MAX_YEAR)
		|| !InRange(gy, -GCAL_MAX_YEAR - 1486, GCAL_MAX_YEAR - 1486)
		|| !InRange(gm, 0, 12) || !InRange(gp, 0, 1) || !InRange(gt, 1, 15))
		goto lblInvalidQS;
	// latitudes over 90 and longitudes over 180 degrees were always accepted
	if (!InRange(loc.m_fLatitude, -360.0, 360.0) || !InRange(loc.m_fLongitude, -360.0, 360.0)
		|| !InRange(loc.m_fTimezone, -24.0, 24.0))
		goto lblInvalidQS;
	NormalizeQueryDate(vc);

	earth = (EARTHDATA) loc;

	if (strcmp(szArgQuery, "firstday") == 0) {
		return WriteXML_FirstDay_Year(stdout, loc, vc);
	} else if (strcmp(szArgQuery, "appday") == 0) {
		TResultApp app;
		CalcAppDay(loc, vc, app);
		return WriteXML_AppDay(app);
	} else if (strcmp(szArgQuery, "sankranti") == 0) {
		VCTIME vc2;
		if (!InRange(nCount, -GCAL_MAX_SANKRANTI_DAYS, GCAL_MAX_SANKRANTI_DAYS)) goto lblInvalidQS;
		vc2 = vc;
		vc2 += nCount;

		return WriteXML_Sankrantis(stdout, loc, vc, vc2);
	} else if (strcmp(szArgQuery, "calendar") == 0) {
		TResultCalendar cal;
		if (nCount > GCAL_MAX_CALENDAR_DAYS) goto lblInvalidQS;
		if (nCount < 0) nCount = 0;
		vc.shour = 0;

		CalcCalendar(cal, loc, vc, nCount);

		return WriteCalendarXml(cal, stdout);
	} else if (strcmp(szArgQuery, "gcalendar") == 0) {
		VCTIME vc2;

		vc = GetFirstDayOfYear(earth, vc.year);
		vc.InitWeekDay();
		vc.shour = 0;

		vc2 = GetFirstDayOfYear(earth, vc.year + 1);
		vc2.InitWeekDay();
		vc2.shour = 0;

		TResultCalendar cal;
		vc.shour = 0;
		CalcCalendar(cal, loc, vc, int(vc2.GetJulian() - vc.GetJulian()));

		return WriteCalendarXml(cal, stdout);
	} else if (strcmp(szArgQuery, "naksatra") == 0) {
		return WriteXML_Naksatra(stdout, loc, vc, nCount);
	} else if (strcmp(szArgQuery, "gtithi") == 0) {
		VATIME va1;
		VATIME va2;
		if (tye - vc.year > GCAL_MAX_GTITHI_YEARS) goto lblInvalidQS;
		va1.gyear = vc.year - 1486;
		va1.masa = gm;
		va1.tithi = gp * 15 + gt - 1;
		va2 = va1;
		va2.gyear = tye - 1486;

		return WriteXML_GaurabdaTithi( stdout, loc, va1, va2);
	} else if (strcmp(szArgQuery, "tithi") == 0) {
		return WriteXML_Tithi( stdout, loc, vc);
	} else if (strcmp(szArgQuery, "masastart") == 0) {
		return WriteXML_MasaStart( stdout, loc, vc, 0);
	} else if (strcmp(szArgQuery, "paksastart") == 0) {
		return WriteXML_MasaStart( stdout, loc, vc, 1);
	} else if (strcmp(szArgQuery, "next") == 0) {
		VATIME va;
		va.masa = AvcComboMasaToMasa(gm);
		va.tithi = gt - 1 + gp * 15;
		return WriteXML_GaurabdaNextTithi( stdout, loc, vc, va);
	} else if (strcmp(szArgQuery, "gnaksatra") == 0) {
		vc = GetFirstDayOfMasa(earth, gy, AvcComboMasaToMasa(gm));
		// no such masa in this year: the date is of the year 0 or -1, not of the one asked for
		if (vc.month < 1 || vc.year < gy + 1485 || vc.year > gy + 1488) goto lblInvalidQS;
		return WriteXML_Naksatra( stdout, loc, vc, nCount);
	} else {
		lblInvalidQS: return NULL;
	}

	return NULL;
}

const char* AnalyzeQueryString(const char *mQueryString, int xmlSize) {
	char * szQuery = (char *)malloc(strlen(mQueryString) + 1);
	if (szQuery == NULL) return NULL;
	strcpy(szQuery, mQueryString);

	const char * xmlOut = AnalyzeQuery(szQuery);

	free(szQuery);
	return xmlOut;
}

// NewStringUTF() takes only the modified UTF-8 of JNI, and CheckJNI of Android aborts on anything
// else, while a place name decoded from %XX can hold any bytes. What is not UTF-8 becomes U+FFFD.
static jstring NewStringFromUtf8(JNIEnv * env, const char * str) {
	const unsigned char * s = (const unsigned char *)str;
	jchar * chars = (jchar *)malloc((strlen(str) + 1) * sizeof(jchar));
	jsize n = 0;
	jstring result;

	if (chars == NULL) return NULL;
	while (*s) {
		unsigned int c = *s++;
		if (c >= 0x80) {
			int nMore = (c >= 0xF0 && c <= 0xF4) ? 3 : (c >= 0xE0 && c < 0xF0) ? 2 : (c >= 0xC0 && c < 0xE0) ? 1 : 0;
			unsigned int code = nMore == 3 ? c & 0x07 : nMore == 2 ? c & 0x0F : c & 0x1F;
			int i = 0;
			// the final zero is not a continuation byte, so this never runs over it
			while (i < nMore && (s[i] & 0xC0) == 0x80) code = (code << 6) | (s[i++] & 0x3F);
			if (nMore == 0 || i < nMore || (nMore == 3 && (code < 0x10000 || code > 0x10FFFF))) {
				c = 0xFFFD;
			} else {
				c = code;
				s += nMore;
			}
		}
		if (c >= 0x10000) {
			chars[n++] = jchar(0xD800 + ((c - 0x10000) >> 10));
			chars[n++] = jchar(0xDC00 + ((c - 0x10000) & 0x3FF));
		} else {
			chars[n++] = jchar(c);
		}
	}

	result = env->NewString(chars, n);
	free(chars);
	return result;
}

JNIEXPORT jstring JNICALL Java_org_gaurabda_GCalManager_nativeGCal4Query(JNIEnv* env, jclass gcalManager, jstring jQuery) {
	jstring result = NULL;

	if (jQuery == NULL) return NULL;

	// The library is full of global state: one query at a time, as if the method were synchronized
	if (env->MonitorEnter(gcalManager) != JNI_OK) return NULL;

	const char* gcalQuery = env->GetStringUTFChars(jQuery, NULL);
	if (gcalQuery != NULL) {
		const char* xmlOut = AnalyzeQueryString(gcalQuery, 0);

		env->ReleaseStringUTFChars(jQuery, gcalQuery);
		if (xmlOut != NULL) result = NewStringFromUtf8(env, xmlOut);
	}

	env->MonitorExit(gcalManager);
	return result;
}
