<?php
// SPDX-License-Identifier: GPL-3.0-only
// Run only through the local helper, as the AzuraCast container user.
require '/var/azuracast/www/vendor/autoload.php';
use App\Entity\Station;
use App\Entity\Repository\SettingsRepository;
use App\Radio\Adapters;
use Doctrine\DBAL\LockMode;
use Doctrine\ORM\EntityManagerInterface;
use Symfony\Component\Process\Process;

function stopRdu(string $message): never {
    fwrite(STDERR, "DEEP · ".$message."\n");
    exit(1);
}

[$action,$slug,$block] = json_decode(stream_get_contents(STDIN),true,flags: JSON_THROW_ON_ERROR);
if (!in_array($action,['on','off','preview'],true) || !str_contains($block,'ladspa.deepdiastemaserver(')) {
    stopRdu('Demande invalide.');
}
$app = App\AppFactory::createApp();
$c = $app->getContainer();
$em = $c->get(EntityManagerInterface::class);
$db = $em->getConnection();
if (!$c->get(SettingsRepository::class)->readSettings()->enable_liquidsoap_editing) {
    stopRdu('Édition Liquidsoap désactivée.');
}
$db->beginTransaction();
$station = $em->getRepository(Station::class)->findOneBy(['short_name'=>$slug]);
if (!$station) stopRdu('Station absente.');
$em->refresh($station,LockMode::PESSIMISTIC_WRITE);
$backend = $c->get(Adapters::class)->requireBackendAdapter($station);
$b = $station->backend_config;
$old = $b->custom_config;
if (!$station->is_enabled || !$station->has_started || $station->needs_restart) {
    stopRdu('Station arrêtée ou modifications en attente. Vérifier AzuraCast.');
}
$preview = $action==='preview';
$enable = $action!=='off';
$original = [$b->audio_processing_method, $b->share_encoders];
$backup = $station->getRadioConfigDir().'/.deep16/autodj-original.json';
$created = false;
$empty = trim((string)$old)==='';
$known = trim(str_replace("\r\n","\n",(string)$old))===trim($block);
if (!$empty && !$known) stopRdu('Champ personnalisé différent. Contenu préservé.');
$path = $backend->getConfigurationPath($station);
$before = file_get_contents($path);
if ($before===false || ($known && !str_contains($before,trim($block))) ||
    ($empty && preg_match('/deepdiastema|rdu_trim_mp3_|rdu_mp3_gain/i',$before))) {
    stopRdu('Le fichier et le champ AzuraCast divergent. Aucun changement.');
}
if ($enable && $known && ($b->isAudioProcessingEnabled() || !$b->share_encoders)) {
    stopRdu('Options modifiées depuis l’activation. Vérifier la station avant de continuer.');
}
if ($enable===$known) {
    $db->rollBack();
    if ($preview) stopRdu('Bloc DEEP déjà présent.');
    echo "DEEP · état déjà demandé, aucune relance.\n";
    exit;
}
if ($enable && file_exists($backup)) stopRdu('Sauvegarde AutoDJ déjà présente. Vérifier la station.');
if (is_link($backup)) stopRdu('Emplacement de sauvegarde inattendu.');
$target = ['none',true];
if (!$enable) {
    if ($b->isAudioProcessingEnabled() || !$b->share_encoders) {
        stopRdu('Options modifiées depuis l’activation. Réglages préservés.');
    }
    // Older versions required these options to be set manually.
    if (is_file($backup)) {
        $saved=json_decode(file_get_contents($backup),true);
        if (($saved['station']??null)!==$slug || !is_string($saved['method']??null)
            || !is_bool($saved['share']??null)) stopRdu('Sauvegarde AutoDJ invalide.');
        $target=[$saved['method'],$saved['share']];
    } else {
        $target=$original;
    }
}
$changed = false;
try {
    $wanted = $enable ? $block : null;
    $b->audio_processing_method=$target[0];
    $b->share_encoders=$target[1];
    if ($b->audio_processing_method!==$target[0]) throw new RuntimeException('Option inconnue');
    $b->setCustomConfigurationSection('custom_config',$wanted);
    $station->backend_config=$b;
    if ($preview) {
        $event=new App\Event\Radio\WriteLiquidsoapConfiguration($station,false,false);
        $c->get(Psr\EventDispatcher\EventDispatcherInterface::class)->dispatch($event);
        $candidate=$event->buildConfiguration();
    } else {
        $candidate=$backend->getCurrentConfiguration($station);
    }
    if ($enable) {
        if (substr_count($candidate,trim($block))!==1) stopRdu('Bloc indisponible.');
        $other=str_replace(trim($block),'',$candidate);
        if (preg_match('/^[^#\n]*(?:stereo_?tool|master_?me|deepdiastema|rdu_mp3_gain|rdu_trim_mp3_|radio\s*=\s*(?:normalize|compress\.exponential)\s*\()/im',$other)) {
            stopRdu('Traitement personnalisé détecté. Aucun changement.');
        }
        foreach ([256,128] as $rate) {
            $pattern='/^radio_enc_mp3_'.$rate.'\s*=\s*ffmpeg\.encode\.audio\(\s*%ffmpeg\(%audio\(codec="libmp3lame"[^\n]*\bb="'.$rate.'k"\)\),\s*radio\s*\)/m';
            if (preg_match_all($pattern,$other)!==1) stopRdu('Sorties MP3 256 et 128 compatibles requises.');
        }
    } elseif (str_contains($candidate,'ladspa.deepdiastemaserver(')) {
        throw new RuntimeException('Bloc DEEP supplémentaire');
    }
    $check=new Process(['liquidsoap','--check','-']);
    $check->setInput($candidate);
    $check->mustRun();
    if ($preview) {
        $db->rollBack();
        echo "DEEP · configuration AutoDJ cible compatible.\n";
        exit;
    }
    if ($enable) {
        $json=json_encode(['station'=>$slug,'method'=>$original[0],'share'=>$original[1]],JSON_THROW_ON_ERROR);
        $file=fopen($backup,'xb');
        if (!$file) throw new RuntimeException('Sauvegarde impossible');
        $created=true;
        if (fwrite($file,$json)!==strlen($json) || !fclose($file) || file_get_contents($backup)!==$json) {
            throw new RuntimeException('Échec sauvegarde');
        }
    }
    // AzuraCast uses explicit Doctrine change tracking. The restart below is
    // part of this transaction. Pre-existing pending changes are refused.
    $station->needs_restart=false;
    $em->persist($station);
    $em->flush();
    $em->refresh($station);
    if (trim((string)$station->backend_config->custom_config)!==trim((string)$wanted)
        || [$station->backend_config->audio_processing_method,$station->backend_config->share_encoders]!==$target) {
        throw new RuntimeException('Persistence');
    }
    // Use the exact validated rendering. A second generation can change
    // volatile metadata even when the station parameters are identical.
    if (file_get_contents($path)!==$before) throw new RuntimeException('Concurrent edit');
    (new Symfony\Component\Filesystem\Filesystem())->dumpFile($path,$candidate);
    $changed=true;
    if (file_get_contents($path)!==$candidate) throw new RuntimeException('Configuration');
    $backend->restart($station);
    $db->commit();
    echo "DEEP · ".($action==='on'?'bloc activé':'champ vidé')." · AutoDJ relancé.\n";
} catch (Throwable $e) {
    if ($db->isTransactionActive()) $db->rollBack();
    if ($changed) {
        try {
            (new Symfony\Component\Filesystem\Filesystem())->dumpFile($path,$before);
            if ($backend->isRunning($station)) $backend->restart($station);
            else $backend->start($station);
        } catch (Throwable) { stopRdu('Échec de reprise. Vérifier immédiatement la station.'); }
    }
    if ($created) unlink($backup);
    stopRdu('Activation interrompue, état antérieur conservé. '.get_class($e));
}

$em->refresh($station);
if (trim((string)$station->backend_config->custom_config)!==trim((string)$wanted)
        || [$station->backend_config->audio_processing_method,$station->backend_config->share_encoders]!==$target) {
    stopRdu('État non confirmé en base après relance.');
}
if (!$enable && is_file($backup) && !unlink($backup)) stopRdu('Sauvegarde non retirée.');
echo "DEEP · bloc et options AutoDJ confirmés en base.\n";
