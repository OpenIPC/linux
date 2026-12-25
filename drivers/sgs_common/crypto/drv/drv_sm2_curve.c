/*
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License version 2 for more details.
 *
 *
 */

#include <cam_os_wrapper.h>

#include "drv_aesdma_internal.h"

static drv_sm2_curve sm2_curves_list[] = {
    // E_DRV_SM2_CURVE_DEFAULT
    {
        .P =
            {
                0xFFFFFFFF,
                0xFFFFFFFF,
                0x00000000,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFE,
            },
        .A =
            {
                0xFFFFFFFC,
                0xFFFFFFFF,
                0x00000000,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFE,
            },
        .B =
            {
                0x4D940E93,
                0xDDBCBD41,
                0x15AB8F92,
                0xF39789F5,
                0xCF6509A7,
                0x4D5A9E4B,
                0x9D9F5E34,
                0x28E9FA9E,
            },
        .G =
            {
                .X =
                    {
                        0x334C74C7,
                        0x715A4589,
                        0xF2660BE1,
                        0x8FE30BBF,
                        0x6A39C994,
                        0x5F990446,
                        0x1F198119,
                        0x32C4AE2C,
                    },
                .Y =
                    {
                        0x2139F0A0,
                        0x02DF32E5,
                        0xC62A4740,
                        0xD0A9877C,
                        0x6B692153,
                        0x59BDCEE3,
                        0xF4F6779C,
                        0xBC3736A2,
                    },
            },
        .N =
            {
                0x39D54123,
                0x53BBF409,
                0x21C6052B,
                0x7203DF6B,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFE,
            },
        .RSqr =
            {
                0x00000003,
                0x00000002,
                0xFFFFFFFF,
                0x00000002,
                0x00000001,
                0x00000001,
                0x00000002,
                0x00000004,
            },
        .Mu =
            {
                0xF15149A0,
                0x12AC6361,
                0xFA323C01,
                0x8DFC2096,
                0x1,
                0x1,
                0x1,
                0x1,
                0x1,
            },
        .precision = DRV_AKCIPHER_KEY_LEN_ECC_256,
    },

    // E_DRV_SM2_CURVE_BRAINPOOLP160R1
    {
        .P =
            {
                0x9515620F,
                0x95B3D813,
                0x60DFC7AD,
                0x737059DC,
                0xE95E4A5F,
            },
        .A =
            {
                0xE8F7C300,
                0xDA745D97,
                0xE2BE61BA,
                0xA280EB74,
                0x340E7BE2,
            },
        .B =
            {
                0xD8675E58,
                0xBDEC95C8,
                0x134FAA2D,
                0x95423412,
                0x1E589A85,
            },
        .G =
            {
                .X =
                    {
                        0xBDBCDBC3,
                        0x31EB5AF7,
                        0x62938C46,
                        0xEA3F6A4F,
                        0xBED5AF16,
                    },
                .Y =
                    {
                        0x16DA6321,
                        0x669C9763,
                        0x38F94741,
                        0x7A1A8EC3,
                        0x1667CB47,
                    },
            },
        .N =
            {
                0x9E60FC09,
                0xD4502940,
                0x60DF5991,
                0x737059DC,
                0xE95E4A5F,
            },
        .RSqr =
            {
                0x25BC14FF,
                0xB333F8D6,
                0xFED717E0,
                0xC0CA7EF8,
                0x6CF12F81,
            },
        .Mu =
            {
                0x033BC7E6,
                0xB54E9909,
                0xF1272478,
                0x86396600,
                0x18D392ED,
                0x1,
            },
        .precision = DRV_AKCIPHER_KEY_LEN_ECC_160,
    },

    // E_DRV_SM2_CURVE_BRAINPOOLP192R1
    {
        .P =
            {
                0xE1A86297,
                0x8FCE476D,
                0x93D18DB7,
                0xA7A34630,
                0x932A36CD,
                0xC302F41D,
            },
        .A =
            {
                0xC69A28EF,
                0xCAE040E5,
                0xFE8685C1,
                0x9C39C031,
                0x76B1E0E1,
                0x6A911740,
            },
        .B =
            {
                0x6FBF25C9,
                0xCA7EF414,
                0x4F4496BC,
                0xDC721D04,
                0x7C28CCA3,
                0x469A28EF,
            },
        .G =
            {
                .X =
                    {
                        0x53375FD6,
                        0x0A2F5C48,
                        0x6CB0F090,
                        0x53B033C5,
                        0xAAB6A487,
                        0xC0A0647E,
                    },
                .Y =
                    {
                        0xFA299B8F,
                        0xE6773FA2,
                        0xC1490002,
                        0x8B5F4828,
                        0x6ABD5BB8,
                        0x14B69086,
                    },
            },
        .N =
            {
                0x9AC4ACC1,
                0x5BE8F102,
                0x9E9E916B,
                0xA7A3462F,
                0x932A36CD,
                0xC302F41D,
            },
        .RSqr =
            {
                0x72C7B21A,
                0xE2474C69,
                0x02C3FE69,
                0x33BF4846,
                0xEED34F10,
                0xB6225126,
            },
        .Mu =
            {
                0x5E71F108,
                0x3A674578,
                0x68D2F9A8,
                0x675BC2FF,
                0xFF1728C8,
                0x500FEA39,
                0x1,
            },
        .precision = DRV_AKCIPHER_KEY_LEN_ECC_192,
    },

    // E_DRV_SM2_CURVE_FIPS186P192
    {
        .P =
            {
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFE,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
            },
        .A =
            {
                0xFFFFFFFC,
                0xFFFFFFFF,
                0xFFFFFFFE,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
            },
        .B =
            {
                0xC146B9B1,
                0xFEB8DEEC,
                0x72243049,
                0x0FA7E9AB,
                0xE59C80E7,
                0x64210519,
            },
        .G =
            {
                .X =
                    {
                        0x82FF1012,
                        0xF4FF0AFD,
                        0x43A18800,
                        0x7CBF20EB,
                        0xB03090F6,
                        0x188DA80E,
                    },
                .Y =
                    {
                        0x1E794811,
                        0x73F977A1,
                        0x6B24CDD5,
                        0x631011ED,
                        0xFFC8DA78,
                        0x07192B95,
                    },
            },
        .N =
            {
                0xB4D22831,
                0x146BC9B1,
                0x99DEF836,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
            },
        .RSqr =
            {
                0x00000001,
                0x00000000,
                0x00000002,
                0x00000000,
                0x00000001,
                0x00000000,
            },
        .Mu =
            {
                0x4B2DD7CF,
                0xEB94364E,
                0x662107C9,
                0x00000000,
                0x00000000,
                0x00000000,
                0x1,
            },
        .precision = DRV_AKCIPHER_KEY_LEN_ECC_192,
    },

    // E_DRV_SM2_CURVE_SECP192K1
    {
        .P =
            {
                0xFFFFEE37,
                0xFFFFFFFE,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
            },
        .A =
            {
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
            },
        .B =
            {
                0x00000003,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
            },
        .G =
            {
                .X =
                    {
                        0xEAE06C7D,
                        0x1DA5D1B1,
                        0x80B7F434,
                        0x26B07D02,
                        0xC057E9AE,
                        0xDB4FF10E,
                    },
                .Y =
                    {
                        0xD95E2F9D,
                        0x4082AA88,
                        0x15BE8634,
                        0x844163D0,
                        0x9C5628A7,
                        0x9B2F2F6D,
                    },
            },
        .N =
            {
                0x74DEFD8D,
                0x0F69466A,
                0x26F2FC17,
                0xFFFFFFFE,
                0xFFFFFFFF,
                0xFFFFFFFF,
            },
        .RSqr =
            {
                0x013C4FD1,
                0x00002392,
                0x00000001,
                0x00000000,
                0x00000000,
                0x00000000,
            },
        .Mu =
            {
                0x8B210276,
                0xF096B995,
                0xD90D03E8,
                0x00000001,
                0x00000000,
                0x00000000,
                0x1,
            },
        .precision = DRV_AKCIPHER_KEY_LEN_ECC_192,
    },

    // E_DRV_SM2_CURVE_BRAINPOOLP224R1
    {
        .P =
            {
                0x7EC8C0FF,
                0x97DA89F5,
                0xB09F0757,
                0x75D1D787,
                0x2A183025,
                0x26436686,
                0xD7C134AA,
            },
        .A =
            {
                0xCAD29F43,
                0xB0042A59,
                0x4E182AD8,
                0xC1530B51,
                0x299803A6,
                0xA9CE6C1C,
                0x68A5E62C,
            },
        .B =
            {
                0x386C400B,
                0x66DBB372,
                0x3E2135D2,
                0xA92369E3,
                0x870713B1,
                0xCFE44138,
                0x2580F63C,
            },
        .G =
            {
                .X =
                    {
                        0xEE12C07D,
                        0x4C1E6EFD,
                        0x9E4CE317,
                        0xA87DC68C,
                        0x340823B2,
                        0x2C7E5CF4,
                        0x0D9029AD,
                    },
                .Y =
                    {
                        0x761402CD,
                        0xCAA3F6D3,
                        0x354B9E99,
                        0x4ECDAC24,
                        0x24C6B89E,
                        0x72C0726F,
                        0x58AA56F7,
                    },
            },
        .N =
            {
                0xA5A7939F,
                0x6DDEBCA3,
                0xD116BC4B,
                0x75D0FB98,
                0x2A183025,
                0x26436686,
                0xD7C134AA,
            },
        .RSqr =
            {
                0x64DCD04F,
                0x7867CA80,
                0x43C20E72,
                0x96AF774C,
                0x3FE8A2AA,
                0x2E6A6CE4,
                0x0578FD59,
            },
        .Mu =
            {
                0x1C8A5BA1,
                0x590A94D3,
                0xBEE15BC3,
                0x603F1E9F,
                0x4E1D543F,
                0x8FD22299,
                0x2FC099F7,
                0x1,
            },
        .precision = DRV_AKCIPHER_KEY_LEN_ECC_224,
    },

    // E_DRV_SM2_CURVE_FIPS186P224
    {
        .P =
            {
                0x00000001,
                0x00000000,
                0x00000000,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
            },
        .A =
            {
                0xFFFFFFFE,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFE,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
            },
        .B =
            {
                0x2355FFB4,
                0x270B3943,
                0xD7BFD8BA,
                0x5044B0B7,
                0xF5413256,
                0x0C04B3AB,
                0xB4050A85,
            },
        .G =
            {
                .X =
                    {
                        0x115C1D21,
                        0x343280D6,
                        0x56C21122,
                        0x4A03C1D3,
                        0x321390B9,
                        0x6BB4BF7F,
                        0xB70E0CBD,
                    },
                .Y =
                    {
                        0x85007E34,
                        0x44D58199,
                        0x5A074764,
                        0xCD4375A0,
                        0x4C22DFE6,
                        0xB5F723FB,
                        0xBD376388,
                    },
            },
        .N =
            {
                0x5C5C2A3D,
                0x13DD2945,
                0xE0B8F03E,
                0xFFFF16A2,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
            },
        .RSqr =
            {
                0x00000001,
                0x00000000,
                0x00000000,
                0xFFFFFFFE,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0x00000000,
            },
        .Mu =
            {
                0xA3A3D5C3,
                0xEC22D6BA,
                0x1F470FC1,
                0x0000E95D,
                0x00000000,
                0x00000000,
                0x00000000,
                0x1,
            },
        .precision = DRV_AKCIPHER_KEY_LEN_ECC_224,
    },

    // E_DRV_SM2_CURVE_BRAINPOOLP256R1
    {
        .P =
            {
                0x1F6E5377,
                0x2013481D,
                0xD5262028,
                0x6E3BF623,
                0x9D838D72,
                0x3E660A90,
                0xA1EEA9BC,
                0xA9FB57DB,
            },
        .A =
            {
                0xF330B5D9,
                0xE94A4B44,
                0x26DC5C6C,
                0xFB8055C1,
                0x417AFFE7,
                0xEEF67530,
                0xFC2C3057,
                0x7D5A0975,
            },
        .B =
            {
                0xFF8C07B6,
                0x6BCCDC18,
                0x5CF7E1CE,
                0x95841629,
                0xBBD77CBF,
                0xF330B5D9,
                0xE94A4B44,
                0x26DC5C6C,
            },
        .G =
            {
                .X =
                    {
                        0x9ACE3262,
                        0x3A4453BD,
                        0xE3BD23C2,
                        0xB9DE27E1,
                        0xFC81B7AF,
                        0x2C4B482F,
                        0xCB7E57CB,
                        0x8BD2AEB9,
                    },
                .Y =
                    {
                        0x2F046997,
                        0x5C1D54C7,
                        0x2DED8E54,
                        0xC2774513,
                        0x14611DC9,
                        0x97F8461A,
                        0xC3DAC4FD,
                        0x547EF835,
                    },
            },
        .N =
            {
                0x974856A7,
                0x901E0E82,
                0xB561A6F7,
                0x8C397AA3,
                0x9D838D71,
                0x3E660A90,
                0xA1EEA9BC,
                0xA9FB57DB,
            },
        .RSqr =
            {
                0xA6465B6C,
                0x8CFEDF7B,
                0x614D4F4D,
                0x5CCE4C26,
                0x6B1AC807,
                0xA1ECDACD,
                0xE5957FA8,
                0x4717AA21,
            },
        .Mu =
            {
                0xCCD10716,
                0x50D73B46,
                0x5FDF55EA,
                0x9BF0088C,
                0x322A7BF4,
                0xBB73ABA8,
                0xA1C55B7E,
                0x818C1131,
                0x1,
            },
        .precision = DRV_AKCIPHER_KEY_LEN_ECC_256,
    },

    // E_DRV_SM2_CURVE_FIPS186P256
    {
        .P =
            {
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000001,
                0xFFFFFFFF,
            },
        .A =
            {
                0xFFFFFFFC,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000001,
                0xFFFFFFFF,
            },
        .B =
            {
                0x27D2604B,
                0x3BCE3C3E,
                0xCC53B0F6,
                0x651D06B0,
                0x769886BC,
                0xB3EBBD55,
                0xAA3A93E7,
                0x5AC635D8,
            },
        .G =
            {
                .X =
                    {
                        0xD898C296,
                        0xF4A13945,
                        0x2DEB33A0,
                        0x77037D81,
                        0x63A440F2,
                        0xF8BCE6E5,
                        0xE12C4247,
                        0x6B17D1F2,
                    },
                .Y =
                    {
                        0x37BF51F5,
                        0xCBB64068,
                        0x6B315ECE,
                        0x2BCE3357,
                        0x7C0F9E16,
                        0x8EE7EB4A,
                        0xFE1A7F9B,
                        0x4FE342E2,
                    },
            },
        .N =
            {
                0xFC632551,
                0xF3B9CAC2,
                0xA7179E84,
                0xBCE6FAAD,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0x00000000,
                0xFFFFFFFF,
            },
        .RSqr =
            {
                0x00000003,
                0x00000000,
                0xFFFFFFFF,
                0xFFFFFFFB,
                0xFFFFFFFE,
                0xFFFFFFFF,
                0xFFFFFFFD,
                0x00000004,
            },
        .Mu =
            {
                0xEEDF9BFE,
                0x012FFD85,
                0xDF1A6C21,
                0x43190552,
                0xFFFFFFFF,
                0xFFFFFFFE,
                0xFFFFFFFF,
                0x00000000,
                0x1,
            },
        .precision = DRV_AKCIPHER_KEY_LEN_ECC_256,
    },

    // E_DRV_SM2_CURVE_SECP256K1
    {
        .P =
            {
                0xFFFFFC2F,
                0xFFFFFFFE,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
            },
        .A =
            {
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
            },
        .B =
            {
                0x00000007,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
            },
        .G =
            {
                .X =
                    {
                        0x16F81798,
                        0x59F2815B,
                        0x2DCE28D9,
                        0x029BFCDB,
                        0xCE870B07,
                        0x55A06295,
                        0xF9DCBBAC,
                        0x79BE667E,
                    },
                .Y =
                    {
                        0xFB10D4B8,
                        0x9C47D08F,
                        0xA6855419,
                        0xFD17B448,
                        0x0E1108A8,
                        0x5DA4FBFC,
                        0x26A3C465,
                        0x483ADA77,
                    },
            },
        .N =
            {
                0xD0364141,
                0xBFD25E8C,
                0xAF48A03B,
                0xBAAEDCE6,
                0xFFFFFFFE,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
            },
        .RSqr =
            {
                0x000E90A1,
                0x000007A2,
                0x00000001,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
            },
        .Mu =
            {
                0x2FC9BEC0,
                0x402DA173,
                0x50B75FC4,
                0x45512319,
                0x00000001,
                0x00000000,
                0x00000000,
                0x00000000,
                0x1,
            },
        .precision = DRV_AKCIPHER_KEY_LEN_ECC_256,
    },

    // E_DRV_SM2_CURVE_ANSIX9P256R1
    {
        .P =
            {
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000001,
                0xFFFFFFFF,
            },
        .A =
            {
                0xFFFFFFFC,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000001,
                0xFFFFFFFF,
            },
        .B =
            {
                0x27D2604B,
                0x3BCE3C3E,
                0xCC53B0F6,
                0x651D06B0,
                0x769886BC,
                0xB3EBBD55,
                0xAA3A93E7,
                0x5AC635D8,
            },
        .G =
            {
                .X =
                    {
                        0xD898C296,
                        0xF4A13945,
                        0x2DEB33A0,
                        0x77037D81,
                        0x63A440F2,
                        0xF8BCE6E5,
                        0xE12C4247,
                        0x6B17D1F2,
                    },
                .Y =
                    {
                        0x37BF51F5,
                        0xCBB64068,
                        0x6B315ECE,
                        0x2BCE3357,
                        0x7C0F9E16,
                        0x8EE7EB4A,
                        0xFE1A7F9B,
                        0x4FE342E2,
                    },
            },
        .N =
            {
                0xFC632551,
                0xF3B9CAC2,
                0xA7179E84,
                0xBCE6FAAD,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0x00000000,
                0xFFFFFFFF,
            },
        .RSqr =
            {
                0x00000003,
                0x00000000,
                0xFFFFFFFF,
                0xFFFFFFFB,
                0xFFFFFFFE,
                0xFFFFFFFF,
                0xFFFFFFFD,
                0x00000004,
            },
        .Mu =
            {
                0xEEDF9BFE,
                0x012FFD85,
                0xDF1A6C21,
                0x43190552,
                0xFFFFFFFF,
                0xFFFFFFFE,
                0xFFFFFFFF,
                0x00000000,
                0x1,
            },
        .precision = DRV_AKCIPHER_KEY_LEN_ECC_256,
    },

    // E_DRV_SM2_CURVE_BRAINPOOLP320R1
    {
        .P =
            {
                0xF1B32E27,
                0xFCD412B1,
                0x7893EC28,
                0x4F92B9EC,
                0xF6F40DEF,
                0xF98FCFA6,
                0xD201E065,
                0xE13C785E,
                0x36BC4FB7,
                0xD35E4720,
            },
        .A =
            {
                0x7D860EB4,
                0x92F375A9,
                0x85FFA9F4,
                0x66190EB0,
                0xF5EB79DA,
                0xA2A73513,
                0x6D3F3BB8,
                0x83CCEBD4,
                0x8FBAB0F8,
                0x3EE30B56,
            },
        .B =
            {
                0x8FB1F1A6,
                0x6F5EB4AC,
                0x88453981,
                0xCC31DCCD,
                0x9554B49A,
                0xE13F4134,
                0x40688A6F,
                0xD3AD1986,
                0x9DFDBC42,
                0x52088394,
            },
        .G =
            {
                .X =
                    {
                        0x39E20611,
                        0x10AF8D0D,
                        0x10A599C7,
                        0xE7871E2A,
                        0x0A087EB6,
                        0xF20137D1,
                        0x8EE5BFE6,
                        0x5289BCC4,
                        0xFB53D8B8,
                        0x43BD7E9A,
                    },
                .Y =
                    {
                        0x692E8EE1,
                        0xD35245D1,
                        0xAAAC6AC7,
                        0xA9C77877,
                        0x117182EA,
                        0x0743FFED,
                        0x7F77275E,
                        0xAB409324,
                        0x45EC1CC8,
                        0x14FDD055,
                    },
            },
        .N =
            {
                0x44C59311,
                0x8691555B,
                0xEE8658E9,
                0x2D482EC7,
                0xB68F12A3,
                0xF98FCFA5,
                0xD201E065,
                0xE13C785E,
                0x36BC4FB7,
                0xD35E4720,
            },
        .RSqr =
            {
                0x743B52F9,
                0x994EE88A,
                0x906978EF,
                0xC2478A8D,
                0x30C5B676,
                0x1F4C881F,
                0xE614D6D2,
                0x5455A964,
                0x6C2D9252,
                0xA259BA4A,
            },
        .Mu =
            {
                0xAFA14203,
                0x059081EA,
                0xA154E856,
                0x80461C1B,
                0xF8341FE6,
                0x22B851A6,
                0x89AD9837,
                0x4195C155,
                0xAF1AA120,
                0x360E55A5,
                0x1,
            },
        .precision = DRV_AKCIPHER_KEY_LEN_ECC_320,
    },

    // E_DRV_SM2_CURVE_BRAINPOOLP384R1
    {
        .P =
            {
                0x3107EC53,
                0x87470013,
                0x901D1A71,
                0xACD3A729,
                0x7FB71123,
                0x12B1DA19,
                0xED5456B4,
                0x152F7109,
                0x50E641DF,
                0x0F5D6F7E,
                0xA3386D28,
                0x8CB91E82,
            },
        .A =
            {
                0x22CE2826,
                0x04A8C7DD,
                0x503AD4EB,
                0x8AA5814A,
                0xBA91F90F,
                0x139165EF,
                0x4FB22787,
                0xC2BEA28E,
                0xCE05AFA0,
                0x3C72080A,
                0x3D8C150C,
                0x7BC382C6,
            },
        .B =
            {
                0xFA504C11,
                0x3AB78696,
                0x95DBC994,
                0x7CB43902,
                0x3EEB62D5,
                0x2E880EA5,
                0x07DCD2A6,
                0x2FB77DE1,
                0x16F0447C,
                0x8B39B554,
                0x22CE2826,
                0x04A8C7DD,
            },
        .G =
            {
                .X =
                    {
                        0x47D4AF1E,
                        0xEF87B2E2,
                        0x36D646AA,
                        0xE826E034,
                        0x0CBD10E8,
                        0xDB7FCAFE,
                        0x7EF14FE3,
                        0x8847A3E7,
                        0xB7C13F6B,
                        0xA2A63A81,
                        0x68CF45FF,
                        0x1D1C64F0,
                    },
                .Y =
                    {
                        0x263C5315,
                        0x42820341,
                        0x77918111,
                        0x0E464621,
                        0xF9912928,
                        0xE19C054F,
                        0xFEEC5864,
                        0x62B70B29,
                        0x95CFD552,
                        0x5CB1EB8E,
                        0x20F9C2A4,
                        0x8ABE1D75,
                    },
            },
        .N =
            {
                0xE9046565,
                0x3B883202,
                0x6B7FC310,
                0xCF3AB6AF,
                0xAC0425A7,
                0x1F166E6C,
                0xED5456B3,
                0x152F7109,
                0x50E641DF,
                0x0F5D6F7E,
                0xA3386D28,
                0x8CB91E82,
            },
        .RSqr =
            {
                0x40B64BDE,
                0x087CEFFF,
                0x3D7FD965,
                0x53528334,
                0xC9940899,
                0x8E28F99C,
                0x9918D5AF,
                0x62140191,
                0xA57E052C,
                0xD5C6EF3B,
                0x178DF842,
                0x36BF6883,
            },
        .Mu =
            {
                0xF8A71F8A,
                0x600ADCCC,
                0x7A652109,
                0x189FDB46,
                0x165031E7,
                0xC506F2FE,
                0xCAE56EE1,
                0xDDA2C449,
                0x3CC6FA65,
                0xFF25ADFD,
                0x6D8EC6B8,
                0xD1B575B1,
                0x1,
            },
        .precision = DRV_AKCIPHER_KEY_LEN_ECC_384,
    },

    // E_DRV_SM2_CURVE_FIPS186P384
    {
        .P =
            {
                0xFFFFFFFF,
                0x00000000,
                0x00000000,
                0xFFFFFFFF,
                0xFFFFFFFE,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
            },
        .A =
            {
                0xFFFFFFFC,
                0x00000000,
                0x00000000,
                0xFFFFFFFF,
                0xFFFFFFFE,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
            },
        .B =
            {
                0xD3EC2AEF,
                0x2A85C8ED,
                0x8A2ED19D,
                0xC656398D,
                0x5013875A,
                0x0314088F,
                0xFE814112,
                0x181D9C6E,
                0xE3F82D19,
                0x988E056B,
                0xE23EE7E4,
                0xB3312FA7,
            },
        .G =
            {
                .X =
                    {
                        0x72760AB7,
                        0x3A545E38,
                        0xBF55296C,
                        0x5502F25D,
                        0x82542A38,
                        0x59F741E0,
                        0x8BA79B98,
                        0x6E1D3B62,
                        0xF320AD74,
                        0x8EB1C71E,
                        0xBE8B0537,
                        0xAA87CA22,
                    },
                .Y =
                    {
                        0x90EA0E5F,
                        0x7A431D7C,
                        0x1D7E819D,
                        0x0A60B1CE,
                        0xB5F0B8C0,
                        0xE9DA3113,
                        0x289A147C,
                        0xF8F41DBD,
                        0x9292DC29,
                        0x5D9E98BF,
                        0x96262C6F,
                        0x3617DE4A,
                    },
            },
        .N =
            {
                0xCCC52973,
                0xECEC196A,
                0x48B0A77A,
                0x581A0DB2,
                0xF4372DDF,
                0xC7634D81,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
            },
        .RSqr =
            {
                0x00000001,
                0xFFFFFFFE,
                0x00000000,
                0x00000002,
                0x00000000,
                0xFFFFFFFE,
                0x00000000,
                0x00000002,
                0x00000001,
                0x00000000,
                0x00000000,
                0x00000000,
            },
        .Mu =
            {
                0x333AD68D,
                0x1313E695,
                0xB74F5885,
                0xA7E5F24D,
                0x0BC8D220,
                0x389CB27E,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x1,
            },
        .precision = DRV_AKCIPHER_KEY_LEN_ECC_384,
    },

    // E_DRV_SM2_CURVE_BRAINPOOLP512R1
    {
        .P =
            {
                0x583A48F3,
                0x28AA6056,
                0x2D82C685,
                0x2881FF2F,
                0xE6A380E6,
                0xAECDA12A,
                0x9BC66842,
                0x7D4D9B00,
                0x70330871,
                0xD6639CCA,
                0xB3C9D20E,
                0xCB308DB3,
                0x33C9FC07,
                0x3FD4E6AE,
                0xDBE9C48B,
                0xAADD9DB8,
            },
        .A =
            {
                0x77FC94CA,
                0xE7C1AC4D,
                0x2BF2C7B9,
                0x7F1117A7,
                0x8B9AC8B5,
                0x0A2EF1C9,
                0xA8253AA1,
                0x2DED5D5A,
                0xEA9863BC,
                0xA83441CA,
                0x3DF91610,
                0x94CBDD8D,
                0xAC234CC5,
                0xE2327145,
                0x8B603B89,
                0x7830A331,
            },
        .B =
            {
                0x8016F723,
                0x2809BD63,
                0x5EBAE5DD,
                0x984050B7,
                0xDC083E67,
                0x77FC94CA,
                0xE7C1AC4D,
                0x2BF2C7B9,
                0x7F1117A7,
                0x8B9AC8B5,
                0x0A2EF1C9,
                0xA8253AA1,
                0x2DED5D5A,
                0xEA9863BC,
                0xA83441CA,
                0x3DF91610,
            },
        .G =
            {
                .X =
                    {
                        0xBCB9F822,
                        0x8B352209,
                        0x406A5E68,
                        0x7C6D5047,
                        0x93B97D5F,
                        0x50D1687B,
                        0xE2D0D48D,
                        0xFF3B1F78,
                        0xF4D0098E,
                        0xB43B62EE,
                        0xB5D916C1,
                        0x85ED9F70,
                        0x9C4C6A93,
                        0x5A21322E,
                        0xD82ED964,
                        0x81AEE4BD,
                    },
                .Y =
                    {
                        0x3AD80892,
                        0x78CD1E0F,
                        0xA8F05406,
                        0xD1CA2B2F,
                        0x8A2763AE,
                        0x5BCA4BD8,
                        0x4A5F485E,
                        0xB2DCDE49,
                        0x881F8111,
                        0xA000C55B,
                        0x24A57B1A,
                        0xF209F700,
                        0xCF7822FD,
                        0xC0EABFA9,
                        0x566332EC,
                        0x7DDE385D,
                    },
            },
        .N =
            {
                0x9CA90069,
                0xB5879682,
                0x085DDADD,
                0x1DB1D381,
                0x7FAC1047,
                0x41866119,
                0x4CA92619,
                0x553E5C41,
                0x70330870,
                0xD6639CCA,
                0xB3C9D20E,
                0xCB308DB3,
                0x33C9FC07,
                0x3FD4E6AE,
                0xDBE9C48B,
                0xAADD9DB8,
            },
        .RSqr =
            {
                0x6158F205,
                0x49AD144A,
                0x27157905,
                0x793FB130,
                0x905AFFD3,
                0x53B7F9BC,
                0x83514A25,
                0xE0C19A77,
                0xD5898057,
                0x19486FD8,
                0xD42BFF83,
                0xA16DAA5F,
                0x2056EECC,
                0x202E1940,
                0xA9FF6450,
                0x3C4C9D05,
            },
        .Mu =
            {
                0xDB57DB37,
                0x2FAFAC64,
                0x15D5C4CE,
                0x0EAF0D90,
                0x59EE4710,
                0x9FF38F5F,
                0x1A235D44,
                0xDB9470C6,
                0xF5BF92F7,
                0x666AD8F2,
                0xCC44EF09,
                0x8373AF60,
                0x03461E1E,
                0x15D5EA2F,
                0xD6DAEB8A,
                0x7F8D7F4E,
                0x1,
            },
        .precision = DRV_AKCIPHER_KEY_LEN_ECC_512,
    },

    // E_DRV_SM2_CURVE_SECP521R1
    {
        .P =
            {
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0x1FF,
            },
        .A =
            {
                0xFFFFFFFC,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0x1FF,
            },
        .B =
            {
                0x6B503F00,
                0xEF451FD4,
                0x3D2C34F1,
                0x3573DF88,
                0x3BB1BF07,
                0x1652C0BD,
                0xEC7E937B,
                0x56193951,
                0x8EF109E1,
                0xB8B48991,
                0x99B315F3,
                0xA2DA725B,
                0xB68540EE,
                0x929A21A0,
                0x8E1C9A1F,
                0x953EB961,
                0x51,
            },
        .G =
            {
                .X =
                    {
                        0xc2e5bd66,
                        0xf97e7e31,
                        0x856a429b,
                        0x3348b3c1,
                        0xa2ffa8de,
                        0xfe1dc127,
                        0xefe75928,
                        0xa14b5e77,
                        0x6b4d3dba,
                        0xf828af60,
                        0x053fb521,
                        0x9c648139,
                        0x2395b442,
                        0x9e3ecb66,
                        0x0404e9cd,
                        0x858e06b7,
                        0xc6,
                    },
                .Y =
                    {
                        0x9FD16650,
                        0x88BE9476,
                        0xA272C240,
                        0x353C7086,
                        0x3FAD0761,
                        0xC550B901,
                        0x5EF42640,
                        0x97EE7299,
                        0x273E662C,
                        0x17AFBD17,
                        0x579B4468,
                        0x98f54449,
                        0x2c7d1bd9,
                        0x5c8a5fb4,
                        0x9a3bc004,
                        0x39296a78,
                        0x118,
                    },
            },
        .N =
            {
                0x91386409,
                0xBB6FB71E,
                0x899C47AE,
                0x3BB5C9B8,
                0xF709A5D0,
                0x7FCC0148,
                0xBF2F966B,
                0x51868783,
                0xFFFFFFFA,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0xFFFFFFFF,
                0x1FF,
            },
        .RSqr =
            {
                0x00000000,
                0x00004000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
            },
        .Mu =
            {
                0x6ec79bf7,
                0x449048e1,
                0x7663b851,
                0xc44a3647,
                0x08f65a2f,
                0x8033feb7,
                0x40d06994,
                0xae79787c,
                0x00000005,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x00000000,
                0x200,
            },
        .precision = DRV_AKCIPHER_KEY_LEN_ECC_521,
    }};

drv_sm2_curve *drv_get_curve(drv_sm2_curve_e ecurve)
{
    if (ecurve < E_DRV_SM2_CURVE_DEFAULT || ecurve >= E_DRV_SM2_CURVE_MAX)
    {
        drv_aesdma_log_error("[%s,%d]Warning: unknown ecurve=%d, return sm2 default curve instead.\r\n", __FUNCTION__,
                             __LINE__, ecurve);
        ecurve = E_DRV_SM2_CURVE_DEFAULT;
    }
    return &sm2_curves_list[ecurve];
}
