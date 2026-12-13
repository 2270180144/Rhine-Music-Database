// 仅引入独立算法，不编译 Flick 的播放器、设备后端及 Flutter 绑定。
#![allow(dead_code)]
#[path = "../../vendor/flick/convolver.rs"]
mod convolver;
#[path = "../../vendor/flick/crossfeed.rs"]
mod crossfeed;
#[path = "../../vendor/flick/dynamics.rs"]
mod dynamics;
#[path = "../../vendor/flick/equalizer.rs"]
mod equalizer;
#[path = "../../vendor/flick/fx.rs"]
mod fx;
use convolver::{Convolver, IR_TAP_CAP};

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
    threshold_db: f32,
    ratio: f32,
    attack_ms: f32,
    release_ms: f32,
    makeup_db: f32,
    input_db: f32,
    ceiling_db: f32,
    recovery_ms: f32,
    balance: f32,
    tempo: f32,
    damp: f32,
    filter_hz: f32,
    delay_ms: f32,
    room_size: f32,
    feedback: f32,
    boost: f32,
    auto_eq: u32,
    ir_mix: f32,
    ir_rate: u32,
    ir_channels: u32,
}

pub struct Processor {
    rate: u32,
    channels: usize,
    boost: f32,
    eq: Equalizer,
    crossfeed: Crossfeed,
    fx: Option<SpatialFx>,
    width: f32,
    dynamics: DynamicsChain,
    convolution: Option<Convolver>,
}

impl Processor {
    fn new(config: &Config, rate: u32, channels: u32, ir: &[f32]) -> Option<Self> {
        if !(8000..=384000).contains(&rate)
            || !(1..=2).contains(&channels)
            || !(-36.0..=24.0).contains(&config.preamp_db)
            || !(0.0..=2.0).contains(&config.width)
            || !(0.0..=1.0).contains(&config.room_mix)
            || !(0.0..=1.0).contains(&config.ir_mix)
            || config.crossfeed > 3
            || !(-36.0..=0.0).contains(&config.threshold_db)
            || !(1.0..=12.0).contains(&config.ratio)
            || !(1.0..=100.0).contains(&config.attack_ms)
            || !(20.0..=500.0).contains(&config.release_ms)
            || !(-20.0..=20.0).contains(&config.makeup_db)
            || !(0.0..=12.0).contains(&config.input_db)
            || !(-12.0..=-0.1).contains(&config.ceiling_db)
            || !(20.0..=300.0).contains(&config.recovery_ms)
            || !(-1.0..=1.0).contains(&config.balance)
            || !(0.5..=2.0).contains(&config.tempo)
            || !(0.0..=1.0).contains(&config.damp)
            || !(200.0..=18000.0).contains(&config.filter_hz)
            || !(10.0..=1600.0).contains(&config.delay_ms)
            || !(0.0..=1.0).contains(&config.room_size)
            || !(0.0..=0.95).contains(&config.feedback)
            || !(1.0..=2.0).contains(&config.boost)
        {
            return None;
        }
        let convolution = if config.ir_mix > 0.0 {
            let n = config.ir_channels as usize;
            if !(1..=2).contains(&n)
                || !(8000..=192000).contains(&config.ir_rate)
                || ir.is_empty()
                || ir.len() % n != 0
                || ir.len() / n > IR_TAP_CAP
                || !ir.iter().all(|x| x.is_finite() && x.abs() <= 16.0)
            {
                return None;
            }
            let mut effect = Convolver::new(rate);
            let count = ir.len() / n;
            let taps = (count * rate as usize)
                .div_ceil(config.ir_rate as usize)
                .min(IR_TAP_CAP);
            let mut planes = vec![vec![0.; taps]; n];
            // 同采样率原样保留。异率用 Hann 窗 sinc 限带，按脉冲面积归一化。
            if rate == config.ir_rate {
                for (i, frame) in ir.chunks_exact(n).enumerate() {
                    for c in 0..n {
                        planes[c][i] = frame[c];
                    }
                }
            } else {
                let scale = rate as f64 / config.ir_rate as f64;
                let cutoff = scale.min(1.);
                let radius = 12. / cutoff;
                for i in 0..taps {
                    let pos = i as f64 / scale;
                    for j in
                        (pos - radius).ceil() as usize..count.min((pos + radius).ceil() as usize)
                    {
                        let x = (pos - j as f64) * cutoff * std::f64::consts::PI;
                        let sinc = if x.abs() < 1e-9 { 1. } else { x.sin() / x };
                        let weight = (0.5 + 0.5 * (x / 12.).cos()) * sinc * cutoff / scale;
                        for c in 0..n {
                            planes[c][i] += ir[j * n + c] * weight as f32;
                        }
                    }
                }
            }
            effect.load_ir(planes);
            effect.set(true, config.ir_mix);
            Some(effect)
        } else {
            None
        };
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
            && (config.balance != 0.0
                || config.width != 1.0
                || config.room_mix > 0.0
                || config.crossfeed != 0);
        if specs.is_empty()
            && config.preamp_db == 0.0
            && config.boost == 1.0
            && convolution.is_none()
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
        let fx = (channels == 2 && (config.room_mix > 0.0 || config.balance != 0.0)).then(|| {
            let mut effect = SpatialFx::new(rate);
            effect.set(
                true,
                config.balance,
                config.tempo,
                config.damp,
                config.filter_hz,
                config.delay_ms,
                config.room_size,
                config.room_mix,
                config.feedback,
                config.width,
            );
            effect
        });
        let mut dynamics = DynamicsChain::new(rate);
        dynamics.set_compressor(
            config.compressor != 0,
            config.threshold_db,
            config.ratio,
            config.attack_ms,
            config.release_ms,
            config.makeup_db,
        );
        dynamics.set_limiter(
            config.limiter != 0,
            config.input_db,
            config.ceiling_db,
            config.recovery_ms,
        );
        Some(Self {
            rate,
            channels: channels as usize,
            boost: config.boost,
            eq,
            crossfeed,
            fx,
            width: config.width,
            dynamics,
            convolution,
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
        if let Some(effect) = &mut self.convolution {
            effect.reconfigure_sample_rate(self.rate);
        }
        self.dynamics.reset_history();
    }
}

#[no_mangle]
pub unsafe extern "C" fn rhine_dsp_create_raw(
    config: *const Config,
    rate: u32,
    channels: u32,
    ir: *const f32,
    length: u32,
) -> *mut Processor {
    if length as usize > 2 * IR_TAP_CAP {
        return std::ptr::null_mut();
    }
    let samples = if ir.is_null() {
        &[]
    } else {
        std::slice::from_raw_parts(ir, length as usize)
    };
    config
        .as_ref()
        .and_then(|c| Processor::new(c, rate, channels, samples))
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
    if let Some(effect) = &mut dsp.convolution {
        effect.process(pcm, channels);
    }
    if dsp.boost != 1.0 {
        for sample in pcm.iter_mut() {
            *sample *= dsp.boost;
        }
    }
    dsp.dynamics.process(pcm, channels);
}
