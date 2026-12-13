// 仅引入独立算法，不编译 Flick 的播放器、设备后端及 Flutter 绑定。
#![allow(dead_code)]
#[path = "../../vendor/flick/crossfeed.rs"]
mod crossfeed;
#[path = "../../vendor/flick/dynamics.rs"]
mod dynamics;
#[path = "../../vendor/flick/equalizer.rs"]
mod equalizer;
#[path = "../../vendor/flick/fx.rs"]
mod fx;

use crossfeed::{Crossfeed, CrossfeedLevel};
use dynamics::DynamicsChain;
use equalizer::{EqBandSpec, EqBandType, Equalizer, MAX_BANDS};
use fx::SpatialFx;

#[repr(C)]
struct Band {
    hz: f32,
    db: f32,
    q: f32,
    kind: u32,
}

#[repr(C)]
pub struct Config {
    bands: [Band; MAX_BANDS],
    count: u32,
    preamp_db: f32,
    crossfeed: u32,
    width: f32,
    room_mix: f32,
    compressor: u32,
    limiter: u32,
}

pub struct Processor {
    channels: usize,
    eq: Equalizer,
    crossfeed: Crossfeed,
    fx: Option<SpatialFx>,
    width: f32,
    dynamics: DynamicsChain,
}

impl Processor {
    fn new(config: &Config, rate: u32, channels: u32) -> Option<Self> {
        if !(8000..=384000).contains(&rate)
            || !(1..=2).contains(&channels)
            || !(-36.0..=12.0).contains(&config.preamp_db)
            || !(0.0..=2.0).contains(&config.width)
            || !(0.0..=1.0).contains(&config.room_mix)
            || config.crossfeed > 3
        {
            return None;
        }
        let mut specs = Vec::new();
        for band in config.bands.get(..config.count as usize)? {
            if !(1.0..=192000.0).contains(&band.hz)
                || !(-24.0..=24.0).contains(&band.db)
                || !(0.1..=20.0).contains(&band.q)
            {
                return None;
            }
            let band_type = match band.kind {
                0 => EqBandType::Peaking,
                1 => EqBandType::LowShelf,
                2 => EqBandType::HighShelf,
                _ => return None,
            };
            if band.hz < rate as f32 * 0.5 && band.db != 0.0 {
                specs.push(EqBandSpec {
                    band_type,
                    freq_hz: band.hz,
                    gain_db: band.db,
                    q: band.q,
                });
            }
        }
        // 声道或采样率使全部请求失效时，按旁路处理，不累计处理帧数。
        let stereo = channels == 2
            && (config.width != 1.0 || config.room_mix > 0.0 || config.crossfeed != 0);
        if specs.is_empty()
            && config.preamp_db == 0.0
            && !stereo
            && config.compressor == 0
            && config.limiter == 0
        {
            return None;
        }
        let mut eq = Equalizer::new();
        let params = equalizer::EqParams::from_specs(&specs, config.preamp_db, rate);
        // 按最终 Float32 系数检查二阶滤波器极点，避免低频舍入后自激。
        for coeff in &params.coeffs[..params.active_bands] {
            let a1 = f64::from(coeff[3]);
            let a2 = f64::from(coeff[4]);
            if !(a2.abs() < 1.0 && a1.abs() < 1.0 + a2) {
                return None;
            }
        }
        eq.apply_params(params);
        let mut crossfeed = Crossfeed::new(rate);
        crossfeed.set_level(CrossfeedLevel::from_u8(config.crossfeed as u8));
        let fx = (channels == 2 && config.room_mix > 0.0).then(|| {
            let mut effect = SpatialFx::new(rate);
            effect.set(
                true,
                0.0,
                1.0,
                0.35,
                6500.0,
                38.0,
                0.55,
                config.room_mix,
                0.25,
                config.width,
            );
            effect
        });
        let mut dynamics = DynamicsChain::new(rate);
        dynamics.set_compressor(config.compressor != 0, -18.0, 3.0, 12.0, 140.0, 0.0);
        dynamics.set_limiter(config.limiter != 0, 0.0, -0.8, 80.0);
        Some(Self {
            channels: channels as usize,
            eq,
            crossfeed,
            fx,
            width: config.width,
            dynamics,
        })
    }

    // 跳转仅清理滤波历史。重用延迟线，回调内不创建处理器。
    fn reset(&mut self) {
        self.eq.reset_history();
        let level = self.crossfeed.level();
        self.crossfeed.set_level(CrossfeedLevel::Off);
        self.crossfeed.set_level(level);
        if let Some(effect) = &mut self.fx {
            effect.reset_history();
        }
        self.dynamics.reset_history();
    }
}

#[no_mangle]
pub unsafe extern "C" fn rhine_dsp_create(
    config: *const Config,
    rate: u32,
    channels: u32,
) -> *mut Processor {
    config
        .as_ref()
        .and_then(|c| Processor::new(c, rate, channels))
        .map_or(std::ptr::null_mut(), |p| Box::into_raw(Box::new(p)))
}

#[no_mangle]
pub unsafe extern "C" fn rhine_dsp_destroy(ptr: *mut Processor) {
    if !ptr.is_null() {
        drop(Box::from_raw(ptr));
    }
}

#[no_mangle]
pub unsafe extern "C" fn rhine_dsp_reset(ptr: *mut Processor) {
    if let Some(dsp) = ptr.as_mut() {
        dsp.reset();
    }
}

#[no_mangle]
pub unsafe extern "C" fn rhine_dsp_process(ptr: *mut Processor, samples: *mut f32, frames: u32) {
    let Some(dsp) = ptr.as_mut() else { return };
    if samples.is_null() || frames == 0 {
        return;
    }
    let channels = dsp.channels;
    let pcm = std::slice::from_raw_parts_mut(samples, frames as usize * channels);
    dsp.eq.process(pcm, channels);
    dsp.crossfeed.process(pcm, channels);
    if let Some(effect) = &mut dsp.fx {
        effect.process(pcm, channels);
    } else if channels == 2 && dsp.width != 1.0 {
        // 只调宽度时不申请、清空或运算混响延迟线。
        for pair in pcm.chunks_exact_mut(2) {
            let mid = (pair[0] + pair[1]) * 0.5;
            let side = (pair[0] - pair[1]) * 0.5 * dsp.width;
            pair[0] = (mid + side).clamp(-1.0, 1.0);
            pair[1] = (mid - side).clamp(-1.0, 1.0);
        }
    }
    dsp.dynamics.process(pcm, channels);
}
