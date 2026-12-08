"""Host/executor eligibility and the observed UXP capability flags."""
from dataclasses import dataclass

from . import gradient_map
from .photoshop_version import MIN_PHOTOSHOP, version_tuple
from .plugins import version


UXP_PROTOCOL = (0, 3)


def _known_version(parser, value):
    try:
        return parser(value)
    except ValueError:
        return None


def compatible_executor(value):
    executor = _known_version(version, value)
    return executor is not None and executor[:2] == UXP_PROTOCOL


@dataclass(frozen=True, slots=True)
class UxpCapabilities:
    host: tuple[int, int, int] | None
    executor: tuple[int, int, int] | None
    redraw_reported: bool | None
    legacy_preview_reported: bool
    extended_labels_reported: bool
    imaging_get_pixels: bool
    gradient_map_commit_reported: bool = False

    @classmethod
    def _from_signals(cls, value, executor_field):
        redraw = value.get('document_redraw_available')
        return cls(
            _known_version(version_tuple, value.get('photoshop_version')),
            _known_version(version, value.get(executor_field)),
            redraw if type(redraw) is bool else None,
            value.get('legacy_preview_available') is True,
            value.get('extended_label_colors') is True,
            value.get('layer_preview_available') is True,
            value.get('gradient_map_commit_available') is True,
        )

    @classmethod
    def from_heartbeat(cls, heartbeat):
        return cls._from_signals(heartbeat, 'probe_version')

    @classmethod
    def from_status(cls, status):
        return cls._from_signals(status, 'uxp_version')

    def _host_at_least(self, minimum):
        return self.host is not None and self.host >= minimum

    def _executor_at_least(self, minimum):
        return self.executor is not None and self.executor >= minimum

    @property
    def host_supported(self):
        return self._host_at_least(MIN_PHOTOSHOP)

    @property
    def redraw_expected(self):
        return self._host_at_least((24, 1, 0))

    @property
    def redraw_document(self):
        return self.redraw_expected and self.redraw_reported is True

    @property
    def legacy_preview(self):
        # UXP 0.3.44 added the standalone app.refresh channel for Photoshop 24.0.0.
        minimum = (0, 3, 32) if self._host_at_least((24, 0, 1)) else (0, 3, 44)
        return (self._host_at_least((24, 0, 0)) and not self.redraw_expected and
                self._executor_at_least(minimum) and self.legacy_preview_reported and self.redraw_reported is False)

    @property
    def extended_label_executor(self):
        return self._executor_at_least((0, 3, 79))

    @property
    def extended_label_colors(self):
        return self.extended_label_executor and self._host_at_least((25, 2, 0)) and self.extended_labels_reported

    @property
    def gradient_view(self):
        return self._executor_at_least((0, 3, 110))

    @property
    def gradient_map_commit(self):
        return (self.host == gradient_map.ACTIVE_HOST and self._executor_at_least(gradient_map.MIN_EXECUTOR) and
                self.gradient_map_commit_reported)

    @property
    def layer_pixel_preview_protocol(self):
        return self._executor_at_least((0, 3, 70))

    def public_status(self, *, ready):
        # Readiness comes from the current transport and execution setting.
        active = ready and self.host_supported and self.executor is not None and self.executor[:2] == UXP_PROTOCOL
        return {
            'host_supported': self.host_supported if self.host is not None else None,
            'redraw_document': active and self.redraw_document,
            'legacy_preview': active and self.legacy_preview,
            'extended_label_colors': active and self.extended_label_colors,
            'gradient_view': active and self.gradient_view,
            'gradient_map_commit': active and self.gradient_map_commit,
            'imaging_get_pixels': active and self.imaging_get_pixels,
            'layer_pixel_preview': active and self.imaging_get_pixels and self.layer_pixel_preview_protocol,
        }


def legacy_preview_available(heartbeat):
    return UxpCapabilities.from_heartbeat(heartbeat).legacy_preview
